[ComponentEditorProps(category: "R3D/Aircraft", description: "Tyre touchdown effects: a puff of smoke and a tyre screech where a wheel meets the runway while it still has to spin up")]
class R3D_TouchdownEffectsComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Landing touchdown effects for wheeled aircraft. A wheel coming down from the air at speed touches the runway standing
//! still and is spun up by the tyre's grip in a fraction of a second: the tyre slides, smokes and screeches. How much
//! follows how hard the tyre comes down: a smooth landing leaves a small puff and no sound, a hard one a thick cloud and
//! a loud screech.
//!
//! The machine simulating the aircraft (its wheel contacts are real there) sees each wheel touch down and sends the
//! contact point and how hard it hit to everyone (unreliable RPC, at most one per wheel and landing); every machine with
//! a screen spawns the smoke there and plays the screech from this component's own sound project (no part of the
//! aircraft's sound setup is needed). A dedicated server only relays.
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

	protected VehicleWheeledSimulation m_WheelSim;
	protected RplComponent m_Rpl;
	protected ref array<float> m_aAirSince = {};	// per wheel: world time it left the ground; -1 on the ground
	protected ref array<float> m_aAirRpm = {};		// per wheel: its RPM in the last frame without contact
	protected ref array<float> m_aAirSink = {};		// per wheel: how fast its tyre came down in the last frame without contact, m/s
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
		if (!System.IsConsoleApp() && !m_sScreechSound.IsEmpty())
			AudioSystem.PlayEventInitialize(m_sScreechSound);
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		UpdateScreeches(now);
		if (m_WheelSim && (!m_Rpl || m_Rpl.IsOwner()))
			DetectTouchdowns(owner, now);
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine: a wheel that touches the ground after a while in the air, at speed, still turning slowly
	protected void DetectTouchdowns(IEntity owner, float now)
	{
		int count = m_WheelSim.WheelCount();
		if (m_aAirSince.Count() != count)
		{
			m_aAirSince.Clear();
			m_aAirRpm.Clear();
			m_aAirSink.Clear();
			for (int i = 0; i < count; i++)
			{
				m_aAirSince.Insert(-1);
				m_aAirRpm.Insert(0);
				m_aAirSink.Insert(0);
			}
		}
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
			// how hard the tyre hit, a little less at low speed (less to spin up)
			float speedShare = Math.Clamp(kmh / 200, 0.5, 1);
			float sink = m_aAirSink[w];
			float smoke = 1;
			float screech = 0;
			if (m_fLoudSink > 0)
				smoke = Math.Clamp(sink / m_fLoudSink, 0, 1) * speedShare;
			// the tyre spins up with a screech whenever it smokes: the softest for a smooth touchdown, louder and longer the harder it hit
			screech = Math.Clamp(m_fSoftScreech + (1 - m_fSoftScreech) * smoke, 0, 1);
			Touchdown(m_WheelSim.WheelGetContactPosition(w), smoke, screech);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine: show it here and send it on
	protected void Touchdown(vector at, float smoke, float screech)
	{
		m_iTouchdowns++;
		Play(at, smoke, screech);
		if (!m_Rpl)
			return;
		if (m_Rpl.IsMaster())
			Rpc(RpcDo_Touchdown, at, smoke, screech);
		else
			Rpc(RpcAsk_Touchdown, at, smoke, screech);
	}

	static const float REPORT_RATE = 4;		// touchdowns a second the server passes on for one aircraft ...
	static const float REPORT_BURST = 24;	// ... and this many at once (every wheel of a large aircraft)
	static const float REPORT_REACH = 60;	// m from the aircraft, and what it covers in a second
	protected float m_fReportTokens = REPORT_BURST;
	protected float m_fReportAt;

	//! Server: whether a touchdown reported by the machine that flies it can be one of this aircraft's
	protected bool IsTouchdownPlausible(vector at, float smoke, float screech)
	{
		float now = GetOwner().GetWorld().GetWorldTime() / 1000.0;
		m_fReportTokens = Math.Min(m_fReportTokens + (now - m_fReportAt) * REPORT_RATE, REPORT_BURST);
		m_fReportAt = now;
		if (m_fReportTokens < 1)
			return false;
		m_fReportTokens -= 1;
		if (!R3D_OwnerMoveCheck.IsUsable(at) || !R3D_OwnerMoveCheck.IsUsableNumber(smoke) || !R3D_OwnerMoveCheck.IsUsableNumber(screech))
			return false;
		float reach = REPORT_REACH;
		Physics ph = GetOwner().GetPhysics();
		if (ph)
			reach += ph.GetVelocity().Length();
		return vector.DistanceSq(at, GetOwner().GetOrigin()) < reach * reach;
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	protected void RpcAsk_Touchdown(vector at, float smoke, float screech)
	{
		if (!IsTouchdownPlausible(at, smoke, screech))
			return;
		smoke = Math.Clamp(smoke, 0, 1);
		screech = Math.Clamp(screech, 0, 1);
		Rpc(RpcDo_Touchdown, at, smoke, screech);
		// a hosting player's screen
		if (!System.IsConsoleApp())
			Play(at, smoke, screech);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast)]
	protected void RpcDo_Touchdown(vector at, float smoke, float screech)
	{
		if (m_Rpl && m_Rpl.IsOwner())
			return;	// the simulating machine showed it already
		Play(at, smoke, screech);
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
		AudioHandle handle = AudioSystem.PlayEvent(m_sScreechSound, screechEvent, tm);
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
