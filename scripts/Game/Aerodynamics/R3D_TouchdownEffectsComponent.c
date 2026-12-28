[ComponentEditorProps(category: "R3D/Aircraft", description: "Tyre touchdown effects: a puff of smoke and a tyre screech where a wheel meets the runway while it still has to spin up")]
class R3D_TouchdownEffectsComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Landing touchdown effects for wheeled aircraft. A wheel coming down from the air at speed touches the runway standing
//! still and is spun up by the tyre's grip in a fraction of a second: the tyre slides, smokes and screeches. How much
//! follows how hard the tyre comes down: a smooth landing leaves a small puff and no sound, a hard one a thick cloud and
//! a loud screech.
//!
//! Every player's own machine works this out for itself and nothing is sent: it changes nothing in the game. The machine
//! simulating the aircraft reads its wheel contacts. Elsewhere the wheels are not simulated, so the tyres' height above
//! the ground is watched as the aircraft is drawn there; the puff may differ a little from one screen to another. A
//! dedicated server does nothing.
class R3D_TouchdownEffectsComponent : R3D_AircraftFrameComponent
{
	[Attribute("{CB7FF9B17383E587}Particles/Vehicle/R3D_Tyre_Touchdown_Smoke.ptc", UIWidgets.ResourceNamePicker, "Smoke at the tyre's contact point", "ptc")]
	protected ResourceName m_sSmokeEffect;

	[Attribute("0.35", UIWidgets.EditBox, "Smoke of the smoothest touchdown, as a share of the hardest one's (particle count and size)")]
	protected float m_fSoftSmoke;

	[Attribute("{5E7D0C0A1E7A0001}Sounds/Vehicles/_SharedData/Wheels/R3D_Tyre_Touchdown.acp", UIWidgets.ResourceNamePicker, "Sound project with the screech events (light, medium, hard); empty for none", "acp")]
	protected ResourceName m_sScreechSound;

	[Attribute("SOUND_R3D_TOUCHDOWN_LIGHT", UIWidgets.EditBox, "Screech event for a firm touchdown (level up to 1/3)")]
	protected string m_sScreechLight;

	[Attribute("SOUND_R3D_TOUCHDOWN_MEDIUM", UIWidgets.EditBox, "Screech event for a hard touchdown (level up to 2/3)")]
	protected string m_sScreechMedium;

	[Attribute("SOUND_R3D_TOUCHDOWN_HARD", UIWidgets.EditBox, "Screech event for the hardest touchdowns")]
	protected string m_sScreechHard;

	[Attribute("0.3", UIWidgets.EditBox, "How long the screech of the lightest audible touchdown lasts, seconds (it fades out after)")]
	protected float m_fScreechShort;

	[Attribute("0.8", UIWidgets.EditBox, "How long the screech of the hardest touchdown lasts, seconds")]
	protected float m_fScreechLong;

	[Attribute("90", UIWidgets.EditBox, "No effect below this ground speed, km/h")]
	protected float m_fMinSpeed;

	[Attribute("0.5", UIWidgets.EditBox, "Effect only while the wheel turns slower than this share of its rolling speed (it still has to spin up)")]
	protected float m_fMaxSpinShare;

	[Attribute("1", UIWidgets.EditBox, "The wheel must have been off the ground this long first (no effect for bumps), seconds")]
	protected float m_fMinAirTime;

	[Attribute("0.1", UIWidgets.EditBox, "Screech level of the gentlest touchdown (0..1): every touchdown that puffs smoke screeches, a smooth one softly and briefly")]
	protected float m_fSoftScreech;

	[Attribute("3", UIWidgets.EditBox, "Tyre sink rate at contact for the loudest screech and the most smoke, m/s")]
	protected float m_fLoudSink;

	[Attribute("1500", UIWidgets.EditBox, "Worked out while a camera is within this distance, metres (aircraft simulated elsewhere)")]
	protected float m_fRange;

	static const float NEAR_GROUND = 40;	// m above the ground from which the tyres are watched
	static const float TOUCH_GAP = 0.1;		// m between tyre and ground that counts as touching (the drawn aircraft lags a little)
	static const float LIFT_GAP = 0.5;		// m from which it is off the ground again

	protected ADM_FixedWingSimulation m_FixedWing;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected VehicleWheeledSimulation m_WheelSim;
	protected RplComponent m_Rpl;
	protected ref array<float> m_aAirSince = {};	// per wheel: world time it left the ground; -1 on the ground
	protected ref array<float> m_aAirRpm = {};		// per wheel: its RPM in the last frame without contact
	protected ref array<float> m_aAirSink = {};		// per wheel: how fast its tyre came down in the last frame without contact, m/s
	protected ref array<vector> m_aLastTyre = {};	// per wheel, watched aircraft: where the tyre's lowest point was in the last frame
	protected vector m_vLastAt;						// ... the aircraft's place then
	protected float m_fWatchedKmh;					// ... its speed over the ground, smoothed: a corrected position is no speed
	protected float m_fWatchedAt = -1;				// ... and when; -1: not watched in the last frame
	protected ref array<AudioHandle> m_aScreeches = {};
	protected ref array<float> m_aScreechEnd = {};
	protected float m_fLastSmoke = -1;
	protected float m_fLastScreech = -1;
	protected int m_iTouchdowns;
	protected int m_iScreeches;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_WheelSim = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_FixedWing = ADM_FixedWingSimulation.Cast(owner.FindComponent(ADM_FixedWingSimulation));
		if (System.IsConsoleApp())
			return;	// a dedicated server has no screen
		if (!m_sScreechSound.IsEmpty())
			AudioSystem.PlayEventInitialize(m_sScreechSound);
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		if (!m_Controller)
			m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		UpdateScreeches(now);
		if (!m_WheelSim)
			return;
		if (!m_Rpl || m_Rpl.IsOwner())
		{
			m_fWatchedAt = -1;
			DetectTouchdowns(owner, now);
		}
		else
			WatchTyres(owner, now);
	}

	protected int SetUpWheels()
	{
		int count = m_WheelSim.WheelCount();
		if (m_aAirSince.Count() == count)
			return count;
		m_aAirSince.Clear();
		m_aAirRpm.Clear();
		m_aAirSink.Clear();
		m_aLastTyre.Clear();
		m_fWatchedAt = -1;
		for (int i = 0; i < count; i++)
		{
			m_aAirSince.Insert(-1);
			m_aAirRpm.Insert(0);
			m_aAirSink.Insert(0);
			m_aLastTyre.Insert(vector.Zero);
		}
		return count;
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine: a wheel that touches the ground after a while in the air, at speed, still turning slowly
	protected void DetectTouchdowns(IEntity owner, float now)
	{
		int count = SetUpWheels();
		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		float kmh = ph.GetVelocity().Length() * 3.6;
		for (int w = 0; w < count; w++)
		{
			bool contact = m_WheelSim.WheelHasContact(w);
			if (!contact)
			{
				if (m_aAirSince[w] < 0)
					m_aAirSince[w] = now;
				// the tyre spins up within one physics step of touching: judge the slip by its speed in the air
				m_aAirRpm[w] = Math.AbsFloat(m_WheelSim.WheelGetRPM(w));
				// the tyre's own descent (pitch and roll rates included); in the contact frame the gear already pushes back
				m_aAirSink[w] = -m_WheelSim.WheelGetVelocityWS(w)[1];
				continue;
			}
			float airSince = m_aAirSince[w];
			m_aAirSince[w] = -1;
			if (airSince < 0 || now - airSince < m_fMinAirTime || kmh < m_fMinSpeed)
				continue;
			float radius = Math.Max(m_WheelSim.WheelGetRadius(w), 0.05);
			float rolling = kmh / 3.6 / (2 * Math.PI * radius) * 60;
			if (m_aAirRpm[w] > rolling * m_fMaxSpinShare)
				continue;
			Touchdown(m_WheelSim.WheelGetContactPosition(w), m_aAirSink[w], kmh);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Any other player's machine: each tyre's height above the ground, from where the aircraft is drawn here
	protected void WatchTyres(IEntity owner, float now)
	{
		CameraManager cams = GetGame().GetCameraManager();
		vector org = owner.GetOrigin();
		if (!cams || !cams.CurrentCamera() || vector.DistanceSq(cams.CurrentCamera().GetOrigin(), org) > m_fRange * m_fRange)
		{
			m_fWatchedAt = -1;
			return;
		}
		int count = SetUpWheels();
		bool known = m_fWatchedAt >= 0;
		float dt = now - m_fWatchedAt;
		if (known && dt <= 0)
			return;
		// standing still (parked): nothing can touch down, and no wheel needs a trace. Slow movement adds up until it counts,
		// and so does the time, for a movement that comes in steps
		if (known && vector.DistanceSq(org, m_vLastAt) < 0.0001)
		{
			if (dt > 0.5)
			{
				m_fWatchedKmh = 0;
				m_fWatchedAt = now;
			}
			return;
		}
		m_fWatchedAt = now;
		vector went = org - m_vLastAt;
		m_vLastAt = org;
		went[1] = 0;
		if (!known)
			m_fWatchedKmh = 0;
		else
			m_fWatchedKmh = Math.Lerp(m_fWatchedKmh, Math.Min(went.Length() / dt * 3.6, 1000), Math.Clamp(dt * 4, 0, 1));
		bool high = org[1] - owner.GetWorld().GetSurfaceY(org[0], org[2]) > NEAR_GROUND;
		for (int w = 0; w < count; w++)
		{
			vector tyre;
			if (!TyreBottom(owner, w, tyre))
				continue;
			vector moved = tyre - m_aLastTyre[w];
			m_aLastTyre[w] = tyre;
			vector ground;
			float gap = LIFT_GAP;
			if (!high)
				gap = GapBelow(owner, tyre, ground);
			if (gap >= LIFT_GAP)
			{
				if (m_aAirSince[w] < 0)
					m_aAirSince[w] = now;
			}
			if (gap > TOUCH_GAP)
			{
				if (known)	// smoothed over a few frames: the drawn position comes in steps
					m_aAirSink[w] = Math.Lerp(m_aAirSink[w], -moved[1] / dt, Math.Clamp(dt * 8, 0, 1));
				continue;
			}
			float airSince = m_aAirSince[w];
			m_aAirSince[w] = -1;
			if (!known || airSince < 0 || now - airSince < m_fMinAirTime)
				continue;
			if (m_fWatchedKmh >= m_fMinSpeed && (!m_Controller || m_Controller.IsGearDeployed()))
				Touchdown(ground, m_aAirSink[w], m_fWatchedKmh);
		}
	}

	//! World position of the lowest point of a wheel's tyre, from the gear leg it belongs to; false when it has none
	protected bool TyreBottom(IEntity owner, int w, out vector at)
	{
		// good across and fore and aft, but not in height (see ADM_FixedWingSimulation): that comes from the leg
		vector wheel = m_WheelSim.WheelGetPosition(w);
		if (!m_FixedWing)
			return false;
		float best = float.MAX;
		foreach (ADM_LandingGear gear : m_FixedWing.GetGear())
		{
			if (!gear.m_vPosition)
				continue;
			vector leg = gear.m_vPosition.GetModelTransformAxis(3);
			float d = (leg[0] - wheel[0]) * (leg[0] - wheel[0]) + (leg[2] - wheel[2]) * (leg[2] - wheel[2]);
			if (d >= best)
				continue;
			best = d;
			at = Vector(wheel[0], leg[1] - m_WheelSim.WheelGetRadius(w), wheel[2]);
		}
		at = owner.CoordToParent(at);
		return best < float.MAX;
	}

	//! Metres from the tyre down to the ground or runway (negative: in it); LIFT_GAP when there is none near
	protected float GapBelow(IEntity owner, vector tyre, out vector ground)
	{
		TraceParam trace = new TraceParam();
		trace.Start = tyre + "0 1 0";
		trace.End = tyre - Vector(0, LIFT_GAP, 0);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		trace.Exclude = owner;
		float share = owner.GetWorld().TraceMove(trace, IsGround);
		if (share >= 1)
			return LIFT_GAP;
		ground = vector.Lerp(trace.Start, trace.End, share);
		return tyre[1] - ground[1];
	}

	protected bool IsGround(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		return e.GetRootParent() != GetOwner().GetRootParent();
	}

	//------------------------------------------------------------------------------------------------
	//! sink: how fast the tyre came down, m/s
	protected void Touchdown(vector at, float sink, float kmh)
	{
		m_iTouchdowns++;
		// how hard the tyre hit, a little less at low speed (less to spin up)
		float smoke = 1;
		if (m_fLoudSink > 0)
			smoke = Math.Clamp(sink / m_fLoudSink, 0, 1) * Math.Clamp(kmh / 200, 0.5, 1);
		// the tyre spins up with a screech whenever it smokes: the softest for a smooth touchdown, louder and longer the harder it hit
		Play(at, smoke, Math.Clamp(m_fSoftScreech + (1 - m_fSoftScreech) * smoke, 0, 1));
	}

	//------------------------------------------------------------------------------------------------
	//! Smoke and screech at a contact point (machines with a screen only). smoke and screech 0..1; screech 0: silent
	protected void Play(vector at, float smoke, float screech)
	{
		if (System.IsConsoleApp())
			return;
		m_fLastSmoke = smoke;
		m_fLastScreech = screech;
		vector tm[4];
		Math3D.MatrixIdentity4(tm);
		tm[3] = at;
		if (!m_sSmokeEffect.IsEmpty())
		{
			ParticleEffectEntitySpawnParams spawn = new ParticleEffectEntitySpawnParams();
			spawn.TransformMode = ETransformMode.WORLD;
			Math3D.MatrixIdentity4(spawn.Transform);
			spawn.Transform[3] = at;
			ParticleEffectEntity fx = ParticleEffectEntity.SpawnParticleEffect(m_sSmokeEffect, spawn);
			float share = m_fSoftSmoke + (1 - m_fSoftSmoke) * Math.Clamp(smoke, 0, 1);
			if (fx && share < 1)
			{
				Particles particles = fx.GetParticles();
				if (particles)
				{
					// -1: every emitter
					particles.MultParam(-1, EmitterParam.BIRTH_RATE, share);
					particles.MultParam(-1, EmitterParam.SIZE, 0.6 + 0.4 * share);
				}
			}
		}
		if (screech <= 0 || m_sScreechSound.IsEmpty())
			return;
		string screechEvent = m_sScreechHard;
		if (screech < 1.0 / 3.0)
			screechEvent = m_sScreechLight;
		else if (screech < 2.0 / 3.0)
			screechEvent = m_sScreechMedium;
		AudioHandle handle = R3D_OutsideMuffle.PlayEvent(m_sScreechSound, screechEvent, tm);
		m_iScreeches++;
		m_aScreeches.Insert(handle);
		m_aScreechEnd.Insert(GetOwner().GetWorld().GetWorldTime() / 1000.0 + m_fScreechShort + (m_fScreechLong - m_fScreechShort) * screech);
	}

	//------------------------------------------------------------------------------------------------
	//! Fade each screech out when its time is up (the samples loop)
	protected void UpdateScreeches(float now)
	{
		for (int i = m_aScreeches.Count() - 1; i >= 0; i--)
		{
			if (now < m_aScreechEnd[i])
				continue;
			AudioSystem.TerminateSoundFadeOut(m_aScreeches[i], true, 0.25);
			m_aScreeches.Remove(i);
			m_aScreechEnd.Remove(i);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		foreach (AudioHandle handle : m_aScreeches)
		{
			AudioSystem.TerminateSound(handle);
		}
		m_aScreeches.Clear();
		m_aScreechEnd.Clear();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Smoke (0..1) of the last touchdown shown here; -1 before any (tests)
	float GetLastSmoke()
	{
		return m_fLastSmoke;
	}

	//! Screech level (0..1, lowest for a smooth touchdown) of the last touchdown shown here; -1 before any (tests)
	float GetLastScreech()
	{
		return m_fLastScreech;
	}

	//! Screeches started on this machine (tests)
	int GetScreechCount()
	{
		return m_iScreeches;
	}

	//! Wheel touchdowns seen on this (simulating) machine (tests)
	int GetTouchdownCount()
	{
		return m_iTouchdowns;
	}
}
