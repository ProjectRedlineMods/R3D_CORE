[ComponentEditorProps(category: "R3D/Aircraft", description: "Tyre touchdown effects: a puff of smoke and a tyre chirp where a wheel meets the runway while it still has to spin up")]
class R3D_TouchdownEffectsComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Landing touchdown effects for wheeled aircraft. A wheel coming down from the air at speed touches the runway standing
//! still and is spun up by the tyre's grip in a fraction of a second: the tyre slides, smokes and chirps.
//!
//! The machine simulating the aircraft (its wheel contacts are real there) sees each wheel touch down and sends the
//! contact point and an intensity to everyone (unreliable RPC, at most one per wheel and landing); every machine with a
//! screen spawns the smoke there and plays the vehicle sound component's skid event for a moment. A dedicated server
//! only relays.
class R3D_TouchdownEffectsComponent : R3D_AircraftFrameComponent
{
	[Attribute("{CB7FF9B17383E587}Particles/Vehicle/R3D_Tyre_Touchdown_Smoke.ptc", UIWidgets.ResourceNamePicker, "Smoke at the tyre's contact point", "ptc")]
	protected ResourceName m_sSmokeEffect;

	[Attribute("SOUND_TIRE_SKID_FRONT_LEFT_LP", UIWidgets.EditBox, "Skid sound event on the vehicle sound component; empty for none")]
	protected string m_sSkidEvent;

	[Attribute("Skid", UIWidgets.EditBox, "Sound signal the skid event's volume follows (held at the touchdown intensity while it plays)")]
	protected string m_sSkidSignal;

	[Attribute("0.35", UIWidgets.EditBox, "How long the chirp plays, seconds")]
	protected float m_fChirpTime;

	[Attribute("90", UIWidgets.EditBox, "No effect below this ground speed, km/h")]
	protected float m_fMinSpeed;

	[Attribute("0.5", UIWidgets.EditBox, "Effect only while the wheel turns slower than this share of its rolling speed (it still has to spin up)")]
	protected float m_fMaxSpinShare;

	[Attribute("1", UIWidgets.EditBox, "The wheel must have been off the ground this long first (no effect for bumps), seconds")]
	protected float m_fMinAirTime;

	protected VehicleWheeledSimulation m_WheelSim;
	protected SoundComponent m_Sound;
	protected RplComponent m_Rpl;
	protected ref array<float> m_aAirSince = {};	// per wheel: world time it left the ground; -1 on the ground
	protected ref array<float> m_aAirRpm = {};		// per wheel: its RPM in the last frame without contact
	protected ref array<AudioHandle> m_aChirps = {};
	protected ref array<float> m_aChirpEnd = {};
	protected ref array<float> m_aChirpLevel = {};
	protected int m_iTouchdowns;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_WheelSim = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		// the vehicle sound component carries the wheel sounds (the skid event)
		m_Sound = SoundComponent.Cast(owner.FindComponent(VehicleSoundComponent));
		if (!m_Sound)
			m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		UpdateChirps(now);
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
			for (int i = 0; i < count; i++)
			{
				m_aAirSince.Insert(-1);
				m_aAirRpm.Insert(0);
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
			float level = Math.Clamp(kmh / 250, 0.3, 1);
			vector at = m_WheelSim.WheelGetContactPosition(w);
			Touchdown(at, level);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Simulating machine: show it here and send it on
	protected void Touchdown(vector at, float level)
	{
		m_iTouchdowns++;
		Play(at, level);
		if (!m_Rpl)
			return;
		if (m_Rpl.IsMaster())
			Rpc(RpcDo_Touchdown, at, level);
		else
			Rpc(RpcAsk_Touchdown, at, level);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	protected void RpcAsk_Touchdown(vector at, float level)
	{
		Rpc(RpcDo_Touchdown, at, level);
		// a hosting player's screen
		if (!System.IsConsoleApp())
			Play(at, level);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast)]
	protected void RpcDo_Touchdown(vector at, float level)
	{
		if (m_Rpl && m_Rpl.IsOwner())
			return;	// the simulating machine showed it already
		Play(at, level);
	}

	//------------------------------------------------------------------------------------------------
	//! Smoke and chirp at a contact point (machines with a screen only)
	protected void Play(vector at, float level)
	{
		if (System.IsConsoleApp())
			return;
		if (!m_sSmokeEffect.IsEmpty())
		{
			ParticleEffectEntitySpawnParams spawn = new ParticleEffectEntitySpawnParams();
			spawn.TransformMode = ETransformMode.WORLD;
			Math3D.MatrixIdentity4(spawn.Transform);
			spawn.Transform[3] = at;
			ParticleEffectEntity.SpawnParticleEffect(m_sSmokeEffect, spawn);
		}
		if (m_Sound && !m_sSkidEvent.IsEmpty())
		{
			vector tm[4];
			Math3D.MatrixIdentity4(tm);
			tm[3] = at;
			if (!m_sSkidSignal.IsEmpty())
				m_Sound.SetSignalValueStr(m_sSkidSignal, level);
			AudioHandle handle = m_Sound.SoundEventTransform(m_sSkidEvent, tm);
			m_aChirps.Insert(handle);
			m_aChirpEnd.Insert(GetOwner().GetWorld().GetWorldTime() / 1000.0 + m_fChirpTime);
			m_aChirpLevel.Insert(level);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Hold the skid signal while a chirp plays, then stop it
	protected void UpdateChirps(float now)
	{
		if (m_aChirps.IsEmpty() || !m_Sound)
			return;
		float level = 0;
		for (int i = m_aChirps.Count() - 1; i >= 0; i--)
		{
			if (now >= m_aChirpEnd[i])
			{
				m_Sound.Terminate(m_aChirps[i]);
				m_aChirps.Remove(i);
				m_aChirpEnd.Remove(i);
				m_aChirpLevel.Remove(i);
				continue;
			}
			level = Math.Max(level, m_aChirpLevel[i]);
		}
		if (!m_sSkidSignal.IsEmpty())
			m_Sound.SetSignalValueStr(m_sSkidSignal, level);
	}

	//------------------------------------------------------------------------------------------------
	//! Chirps playing now (tests)
	int GetChirpCount()
	{
		return m_aChirps.Count();
	}

	//! Wheel touchdowns seen on this (simulating) machine (tests)
	int GetTouchdownCount()
	{
		return m_iTouchdowns;
	}
}
