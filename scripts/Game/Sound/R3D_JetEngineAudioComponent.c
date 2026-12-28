[ComponentEditorProps(category: "R3D/Aircraft", description: "Jet engine sound: works out every layer's volume and pitch for the aircraft's sound project")]
class R3D_JetEngineAudioComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Works out the gain and pitch of every layer of a jet's engine sound each frame and hands them to its sound project
//! through signals (Arma Reforger). The aircraft mod brings the sound project and its recordings.
//!  - RPM is normalised from idle (0) to maximum (1), from the engines' spooled RPM; SPEED is in metres per second;
//!  - "...Front..." layers are heard from ahead of the aircraft, "...Back..." layers from behind;
//!  - the first engine started plays the startup sample alone, then an equal-power crossfade brings the loops in;
//!    the last engine switched off plays the shutdown sample while the loops ease out under it;
//!  - the idle front/back loops run once per engine (IdleFront1Gain, IdleBack1Gain, IdleFront2Gain ...), each on its own
//!    RPM, so a single running engine sounds like one;
//!  - the cockpit wind, turbulence and avionics are their own sound and carry on in an engine-off glide.
//! Signals: <prefix>ExtOn, <prefix>IntOn, <prefix>AirOn, <prefix>StartTrigger, <prefix>StopTrigger switch the sounds;
//! Idle, IdleFront<n>, IdleBack<n>, Maximum, MaximumFront, Flyby, Distant, DistantFront, DistantBack, IdleCockpit,
//! MaximumCockpit, WindCockpit, TurbulenceCockpit, AvionicsCockpit, Startup, StartupFront, StartupBack, StartupCockpit,
//! Shutdown, ShutdownFront, ShutdownBack, ShutdownCockpit, each with "Gain" and some with "Pitch".
//! For layers of your own, derive from this class and override SetRunningLayers.
//!
//! Runs on every machine that plays sound (not on a dedicated server), remote proxies included (the frame base),
//! from each engine's own replicated state.
class R3D_JetEngineAudioComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.EditBox, "Starts the names of the signals that switch the sounds on: <prefix>ExtOn, IntOn, AirOn, StartTrigger, StopTrigger")]
	protected string m_sPrefix;

	[Attribute("200", UIWidgets.EditBox, "Speed at which the cockpit wind is at full volume, m/s ")]
	protected float m_fWindSpeed;

	[Attribute("0.6", UIWidgets.EditBox, "Pitch rate at which the cockpit turbulence is at full volume, rad/s")]
	protected float m_fTurbulenceRate;

	[Attribute("4", UIWidgets.EditBox, "Seconds of the equal-power crossfade from the startup sample to the running loops")]
	protected float m_fStartupHandover;

	[Attribute("0.8", UIWidgets.EditBox, "Spool (fraction of idle RPM, engines switched on) at which the crossfade to the loops begins, while the startup sample is still spooling up")]
	protected float m_fHandoverSpool;

	[Attribute("60", UIWidgets.EditBox, "Longest the startup sample plays alone, seconds (an engine that never reaches idle)")]
	protected float m_fStartupLimit;

	[Attribute("0", UIWidgets.CheckBox, "The idle loops wind up in level and pitch with the engine from the moment it is switched on, under the startup sample. Off: they wait until the startup sample hands over")]
	protected bool m_bLoopsWindUp;

	[Attribute("3", UIWidgets.EditBox, "Seconds of the equal-power crossfade from the running loops to the shutdown sample")]
	protected float m_fShutdownFade;

	[Attribute("36", UIWidgets.EditBox, "Length of the shutdown sample, seconds")]
	protected float m_fShutdownLength;

	[Attribute("0", UIWidgets.Slider, "How much the shut cockpit muffles the sounds from outside for the player in it: 0 not at all, 1 fully", "0 1 0.05")]
	protected float m_fOutsideMuffle;

	protected SignalsManagerComponent m_Signals;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected SCR_VehicleDamageManagerComponent m_Damage;
	protected ref map<string, int> m_mSignal = new map<string, int>();

	protected bool m_bWasOn;
	protected float m_fPrevSpool;		// mean spool of the frame before
	protected bool m_bStarting;		// startup sample playing alone (engines switched on, not yet all at idle)
	protected float m_fStartTime;		// seconds the startup sample has played
	protected float m_fHandover = 1;	// 0 while the startup sample plays alone, 1 once the loops have taken over
	protected float m_fStopTime = -1;	// seconds since the shutdown sample started (-1: none)
	protected vector m_vLastPos;
	protected bool m_bHavePos;
	protected float m_fRpm;			// mean over the engines: 0 at idle to 1 at maximum
	protected float m_fSpool;		// mean over the engines: 0 stopped to 1 at idle
	protected float m_fSpoolOn;		// lowest spool among the engines switched on (1 when none is)
	protected int m_iOn;			// engines switched on
	protected ref array<float> m_aEngRpm = {};		// each engine: RPM 0 at idle to 1 at maximum
	protected ref array<float> m_aEngSpool = {};	// each engine: 0 stopped to 1 at idle
	protected ref array<string> m_aLayer = {};		// four signal names for each of them
	protected bool m_bSilent;		// nothing to hear, and the signals say so
	protected float m_fLookAgain;	// s until a silent one looks again
	static const float SILENT_LOOK = 0.1;
	protected bool m_bWasInCockpit;
	protected float m_fOutside;		// in the cockpit: 0 its own recordings .. 1 the outside ones (OutsideHeardInCockpit, faded)
	static const float OUTSIDE_FADE = 0.4;	// s from the one to the other

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (RplSession.Mode() == RplMode.Dedicated)
			return;	// no sound on a dedicated server
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Damage = SCR_VehicleDamageManagerComponent.Cast(owner.FindComponent(SCR_VehicleDamageManagerComponent));
		if (!m_Signals || !m_Controller)
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	protected void Set(string name, float value)
	{
		int idx;
		if (!m_mSignal.Find(name, idx))
		{
			idx = m_Signals.AddOrFindSignal(name, 0);
			m_mSignal.Insert(name, idx);
		}
		m_Signals.SetSignalValue(idx, value);
	}

	//------------------------------------------------------------------------------------------------
	//! Reads every engine's own (replicated) state: a single engine started, or one that fails or runs dry, counts
	protected void ReadEngines()
	{
		float rpm = 0;
		float spool = 0;
		m_fRpm = 0;
		m_fSpool = 0;
		m_fSpoolOn = 1;
		m_iOn = 0;
		array<ADM_EngineComponent> engines = m_Controller.GetEngines();
		int count;
		if (engines)
			count = engines.Count();
		// a single-engine aircraft would have no engine 2: the engine-1 layers then carry it alone
		int layers = count;
		if (count == 1)
			layers = 2;
		if (m_aEngRpm.Count() != layers)
		{
			m_aEngRpm.Resize(layers);
			m_aEngSpool.Resize(layers);
		}
		if (count == 0)
			return;
		foreach (int i, ADM_EngineComponent e : engines)
		{
			float r = e.GetRPM();
			float lo = e.GetMinRPM();
			float hi = e.GetMaxRPM();
			float sp = 0;
			if (lo > 0)
				sp = Math.Min(r / lo, 1);
			else if (r > 0)
				sp = 1;
			spool += sp;
			if (e.GetEngineStatus())
			{
				m_iOn++;
				m_fSpoolOn = Math.Min(m_fSpoolOn, sp);
			}
			float er = 0;
			if (hi > lo)
				er = Math.Clamp((r - lo) / (hi - lo), 0, 1);
			rpm += er;
			m_aEngRpm[i] = er;
			m_aEngSpool[i] = sp;
		}
		if (count == 1)
		{
			m_aEngRpm[1] = m_aEngRpm[0];
			m_aEngSpool[1] = m_aEngSpool[0];
		}
		m_fRpm = rpm / count;
		m_fSpool = spool / count;
	}

	//------------------------------------------------------------------------------------------------
	//! Is the local player sitting in this aircraft and looking from the first person?
	protected bool InCockpit(IEntity owner)
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return false;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(me.FindComponent(CompartmentAccessComponent));
		if (!access)
			return false;
		BaseCompartmentSlot slot = access.GetCompartment();
		if (!slot || slot.GetOwner() != owner)
			return false;
		CameraHandlerComponent cam = CameraHandlerComponent.Cast(me.FindComponent(CameraHandlerComponent));
		return !cam || !cam.IsInThirdPerson();
	}

	//------------------------------------------------------------------------------------------------
	//! In the cockpit: how much the engines are heard as from outside, 0 (a shut canopy) to 1 (open, or climbing in or
	//! out). At 1 the cockpit recordings of the engines are silent. An aircraft whose cockpit opens overrides this.
	protected float OutsideHeardInCockpit(IEntity owner)
	{
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		R3D_OutsideMuffle.Listen(owner, false, 0);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! In the cockpit: how much sounds from outside (other aircraft, weapons, blasts) are muffled now
	protected float OutsideMuffleNow()
	{
		return m_fOutsideMuffle * (1 - m_fOutside);
	}

	//------------------------------------------------------------------------------------------------
	//! The local player's seat access: what they are doing at a seat (getting in, getting out)
	protected CompartmentAccessComponent LocalAccess()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!me)
			return null;
		return CompartmentAccessComponent.Cast(me.FindComponent(CompartmentAccessComponent));
	}

	//------------------------------------------------------------------------------------------------
	//! 1 when the camera looks at the nose, 0 from behind ("n_angle" of the sheet)
	protected float ViewAngle(IEntity owner)
	{
		CameraManager cams = GetGame().GetCameraManager();
		if (!cams || !cams.CurrentCamera())
			return 0.5;
		vector cam[4];
		cams.CurrentCamera().GetTransform(cam);
		vector to = owner.GetOrigin() - cam[3];
		if (to.LengthSq() < 0.01)
			return 0.5;
		to.Normalize();
		return 0.5 * Math.AbsFloat(vector.Dot(owner.VectorToParent(vector.Forward), to) - 1);
	}

	//------------------------------------------------------------------------------------------------
	//! for tests and diagnostics
	string DebugState()
	{
		return string.Format("audio: on %1 rpm %2 spool %3 spoolOn %4 starting %5 startTime %6 handover %7 stop %8", m_iOn,
			m_fRpm.ToString(-1, 2), m_fSpool.ToString(-1, 2), m_fSpoolOn.ToString(-1, 2), m_bStarting, m_fStartTime.ToString(-1, 1),
			m_fHandover.ToString(-1, 2), m_fStopTime.ToString(-1, 1));
	}

	//------------------------------------------------------------------------------------------------
	protected static float Flag(bool b)
	{
		if (b)
			return 1;
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Idle and Idle_Front: 1 up to half RPM, easing (smoothstep) to 0.4 at 90 % and holding there, so the whine stays
	//! in the full-power sound
	protected static float IdleCurve(float rpm)
	{
		if (rpm <= 0.5)
			return 1;
		float t = Math.Clamp((rpm - 0.5) / 0.4, 0, 1);
		return 1 - 0.6 * t * t * (3 - 2 * t);
	}

	//------------------------------------------------------------------------------------------------
	//! Level of the loops while an engine winds up to idle or down from it (spool 0..1)
	protected float WindUpLevel(float spool)
	{
		if (m_bLoopsWindUp)
			return spool * spool;
		return spool;
	}

	//------------------------------------------------------------------------------------------------
	//! Pitch factor of the idle loops below idle speed: 1 at idle, falling with the speed of the engine
	protected float WindUpPitch(float spool)
	{
		if (m_bLoopsWindUp)
			return Math.Max(Math.Pow(spool, 1.2), 0.3);
		return 1;
	}

	//------------------------------------------------------------------------------------------------
	//! As the last engine is switched off: does it still turn, so that the shutdown sound plays? The spool of the frame
	//! before counts too: an engine stopped above idle can drop straight to zero RPM.
	protected bool IsStillTurning(float spool, float spoolBefore)
	{
		return Math.Max(spool, spoolBefore) > 0.05;
	}

	//------------------------------------------------------------------------------------------------
	//! The layers of the running engines beyond idle, outside. g: how much of the loops is heard, rpm: 0 idle .. 1 maximum,
	//! front, back: how much of the aircraft's front and back the listener hears, speed30: 0 standing .. 1 from 30 m/s.
	//! An aircraft with layers of its own overrides this.
	protected void SetRunningLayers(float g, float rpm, float front, float back, float speed30)
	{
		Set("MaximumGain", g * rpm);
		Set("MaximumFrontGain", g * rpm * speed30 * front);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (timeSlice <= 0)
			return;
		if (m_bSilent)
		{
			m_fLookAgain -= timeSlice;
			if (m_fLookAgain > 0)
				return;
			m_fLookAgain = SILENT_LOOK;
		}
		bool destroyed = m_Damage && m_Damage.IsDestroyed();
		ReadEngines();
		bool on = !destroyed && m_iOn > 0;
		float rpm = m_fRpm;
		float spool = m_fSpool;

		if (destroyed)
		{
			// a wreck: no startup or shutdown sample left playing
			m_bStarting = false;
			m_fHandover = 1;
			m_fStopTime = -1;
		}
		// startup: the first engine switched on from cold plays the startup sample alone until every engine switched
		// on reaches idle, then it hands over to the loops. A hot start (already at idle) skips the sample; an engine
		// started while another runs just brings its loops up with its spool.
		if (on && !m_bWasOn)
		{
			m_bStarting = m_fSpoolOn < 0.9;
			m_fStartTime = 0;
			m_fHandover = 1;
			if (m_bStarting)
				m_fHandover = 0;
			m_fStopTime = -1;
		}
		if (m_bStarting)
		{
			m_fStartTime += timeSlice;
			if (m_fSpoolOn >= m_fHandoverSpool || m_fStartTime > m_fStartupLimit || !on)
				m_bStarting = false;
		}
		if (!m_bStarting && m_fHandover < 1)
			m_fHandover = Math.Min(m_fHandover + timeSlice / Math.Max(m_fStartupHandover, 0.1), 1);
		// shutdown: the last engine switched off (still turning) plays the shutdown sample whole
		if (!on && m_bWasOn && !destroyed && IsStillTurning(spool, m_fPrevSpool))
			m_fStopTime = 0;
		if (m_fStopTime >= 0)
		{
			m_fStopTime += timeSlice;
			if (m_fStopTime > m_fShutdownLength || on)
				m_fStopTime = -1;
		}
		m_bWasOn = on;
		m_fPrevSpool = spool;

		bool running = on || spool > 0.01;
		bool cockpit = InCockpit(owner);
		// engines cold and nobody in the cockpit: everything has been set to nothing already
		if (!running && !cockpit && m_fStopTime < 0 && m_fHandover >= 1)
		{
			if (m_bSilent)
			{
				m_bHavePos = false;
				return;
			}
			R3D_OutsideMuffle.Listen(owner, false, 0);
			m_bSilent = true;
		}
		else
			m_bSilent = false;
		float ext = 1;
		float inside = 0;
		float systems = 0;	// airflow and avionics: these have no outside recording, so an open canopy leaves them on
		if (cockpit)
		{
			float outside = Math.Clamp(OutsideHeardInCockpit(owner), 0, 1);
			float step = timeSlice / OUTSIDE_FADE;
			if (!m_bWasInCockpit)
				step = 1;	// just sat down, or back from the outside view: no fade
			m_fOutside += Math.Clamp(outside - m_fOutside, -step, step);
			ext = Math.Sin(m_fOutside * Math.PI_HALF);
			inside = Math.Cos(m_fOutside * Math.PI_HALF);
			systems = 1;
			CompartmentAccessComponent access = LocalAccess();
			if (access && access.IsGettingOut())
				systems = inside;	// climbing out: they stay behind
		}
		m_bWasInCockpit = cockpit;
		R3D_OutsideMuffle.Listen(owner, cockpit, OutsideMuffleNow());

		// speed from the position (proxies included)
		vector pos = owner.GetOrigin();
		float speed = 0;
		if (m_bHavePos)
			speed = vector.Distance(pos, m_vLastPos) / timeSlice;
		m_vLastPos = pos;
		m_bHavePos = true;
		float speed30 = Math.Min(speed / 30, 1);

		float n = ViewAngle(owner);
		float front = 0.82 * n + 0.18;
		float back = n * n - 2 * n + 1;

		// the loops: down while the startup sample plays alone, fading in over the handover, down over the
		// shutdown fade, and with the spool while the engines wind up or down
		// equal-power crossfades (sin in, cos out): the startup's tail and the loops overlap with no dip or cut
		float state = Math.Sin(m_fHandover * Math.PI_HALF);
		if (m_bLoopsWindUp)
			state = 1;
		if (m_fStopTime >= 0)
			state *= Math.Max(Math.Cos(Math.Min(m_fStopTime / Math.Max(m_fShutdownFade, 0.1), 1) * Math.PI_HALF), 0);
		if (destroyed)
			state = 0;
		float loops = state * WindUpLevel(spool);

		float idle = IdleCurve(rpm);
		float idlePitch = (0.382 * rpm + 1) * WindUpPitch(spool);
		float distant = 0.7 * rpm + 0.3;
		float g = loops * ext;
		Set("IdleGain", g * idle);
		Set("IdlePitch", idlePitch);
		// per engine: its own spool and RPM
		for (int k = 0; k < m_aEngRpm.Count(); k++)
		{
			if (m_aLayer.Count() <= k * 4)
			{
				string name = "IdleFront" + (k + 1).ToString();
				m_aLayer.Insert(name + "Gain");
				m_aLayer.Insert(name + "Pitch");
				name = "IdleBack" + (k + 1).ToString();
				m_aLayer.Insert(name + "Gain");
				m_aLayer.Insert(name + "Pitch");
			}
			float ge = state * WindUpLevel(m_aEngSpool[k]) * ext;
			float er = m_aEngRpm[k];
			Set(m_aLayer[k * 4], ge * IdleCurve(er) * front);
			Set(m_aLayer[k * 4 + 1], (0.382 * er + 1) * WindUpPitch(m_aEngSpool[k]));
			Set(m_aLayer[k * 4 + 2], ge * Math.Min(2, 1.5 * er + 1) * back);
		}
		SetRunningLayers(g, rpm, front, back, speed30);
		Set("FlybyGain", g * rpm * speed30);
		Set("DistantGain", g * distant);
		Set("DistantFrontGain", g * distant * speed30 * front);
		Set("DistantBackGain", g * distant * back);

		float c = loops * inside;
		float idleCockpit = 1;
		if (rpm >= 0.5)
			idleCockpit = 1 - 0.6 * Math.Pow(2 * rpm - 1, 2);
		Set("IdleCockpitGain", c * idleCockpit);
		Set("IdleCockpitPitch", idlePitch);
		Set("MaximumCockpitGain", c * rpm);
		Set("MaximumCockpitPitch", 1);

		// the airflow (its own sound, so it carries on in an engine-off glide) and the avionics (with electrical power)
		float flow = systems;
		if (destroyed)
			flow = 0;
		float wind = flow * Math.Min(speed / m_fWindSpeed, 1);
		float pitchRate = 0;
		Physics ph = owner.GetPhysics();
		if (ph)
			pitchRate = Math.AbsFloat(owner.VectorToLocal(ph.GetAngularVelocity())[0]);
		float turbulence = flow * Math.Min(pitchRate / m_fTurbulenceRate, 1) * Math.Min(speed / 60, 1);
		Set("WindCockpitGain", wind);
		Set("TurbulenceCockpitGain", turbulence);
		Set("TurbulenceCockpitPitch", 1);
		float avionics = 0;
		if (!destroyed && AvionicsOn())
			avionics = systems;
		Set("AvionicsCockpitGain", avionics);
		Set(m_sPrefix + "AirOn", Flag(wind > 0.01 || turbulence > 0.01 || avionics > 0));

		// one-shots: the start sample alone, then fading out over the handover; the stop sample whole
		float start = 0;
		if (on && m_fHandover < 1)
			start = Math.Max(Math.Cos(m_fHandover * Math.PI_HALF), 0);
		Set(m_sPrefix + "StartTrigger", Flag(on && (m_bStarting || m_fHandover < 1)));
		Set("StartupGain", start * ext);
		Set("StartupFrontGain", start * ext * front);
		Set("StartupBackGain", start * ext * back);
		Set("StartupCockpitGain", start * inside);
		float stop = 0;
		if (m_fStopTime >= 0)
			stop = Math.Sin(Math.Min(m_fStopTime / 0.3, 1) * Math.PI_HALF);	// in over 0.3 s, under the loops' fade
		Set(m_sPrefix + "StopTrigger", Flag(m_fStopTime >= 0));
		Set("ShutdownGain", stop * ext);
		Set("ShutdownFrontGain", stop * ext * front);
		Set("ShutdownBackGain", stop * ext * back);
		Set("ShutdownCockpitGain", stop * inside);

		bool active = !destroyed && (running || m_fStopTime >= 0);
		Set(m_sPrefix + "ExtOn", Flag(active && ext > 0.001));
		Set(m_sPrefix + "IntOn", Flag(active && inside > 0.001));
	}

	//------------------------------------------------------------------------------------------------
	//! Whether the cockpit's avionics loop plays: with electrical power. An aircraft whose loop is the sound of
	//! another system (an APU, say) overrides this.
	protected bool AvionicsOn()
	{
		return m_Controller.GetPowerStatus();
	}
}
