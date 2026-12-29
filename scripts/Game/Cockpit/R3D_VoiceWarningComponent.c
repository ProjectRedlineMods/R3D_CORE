[ComponentEditorProps(category: "R3D/Aircraft", description: "Spoken warnings: Pull up, Stall, Fire")]
class R3D_VoiceWarningComponentClass : ScriptComponentClass
{
}

//! A computer voice in the cockpit, heard by the player aboard only: "Pull up" from the terrain warning
//! (R3D_TerrainAwarenessComponent), "Stall" from the stall warning (R3D_StallWarningComponent), "Fire" from the engine
//! fires (R3D_EngineFireComponent) or, on an aircraft without that, once the airframe burns. One at a time, the most
//! urgent first, and only with electrical power. An aircraft without one of these systems does not get its word.
//! "Altitude" for the terrain caution before "Pull up" is off unless the aircraft names its event.
//! The sound events are in Sounds/Vehicles/_SharedData/Warnings/R3D_VoiceWarning.acp.
class R3D_VoiceWarningComponent : ScriptComponent
{
	[Attribute("SOUND_R3D_VOICE_PULLUP", UIWidgets.EditBox, "Sound event of \"Pull up\"; empty: not said")]
	protected string m_sPullUp;

	[Attribute("", UIWidgets.EditBox, "Sound event of the terrain caution that comes before \"Pull up\" (SOUND_R3D_VOICE_ALTITUDE); empty: not said")]
	protected string m_sAltitude;

	[Attribute("SOUND_R3D_VOICE_STALL", UIWidgets.EditBox, "Sound event of \"Stall\"; empty: not said")]
	protected string m_sStall;

	[Attribute("SOUND_R3D_VOICE_FIRE", UIWidgets.EditBox, "Sound event of \"Fire\"; empty: not said")]
	protected string m_sFire;

	[Attribute("1", UIWidgets.EditBox, "\"Stall\" with this many degrees left before the stall")]
	protected float m_fStallMargin;

	[Attribute("1.8", UIWidgets.EditBox, "Seconds from one warning to the next")]
	protected float m_fRepeat;

	[Attribute("2", UIWidgets.EditBox, "How often \"Fire\" is said when a fire starts")]
	protected int m_iFireTimes;

	[Attribute("15", UIWidgets.EditBox, "Seconds until a fire that still burns is called again; 0: never")]
	protected float m_fFireAgain;

	protected static const float STEP = 0.1;
	protected static const float STALL_HOLD = 0.3;	// seconds the margin must stay too small
	protected static const float STALL_AGAIN = 6;	// seconds after "Stall" in which a new short one is not worth a word
	protected static const float STALL_LONG = 1;	// seconds a new stall has to last then

	protected R3D_TerrainAwarenessComponent m_Terrain;
	protected R3D_StallWarningComponent m_Stall;
	protected R3D_EngineFireComponent m_Fires;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected SoundComponent m_Sound;
	protected float m_fNextStep;
	protected float m_fNextWord;
	protected string m_sLast;
	protected AudioHandle m_Playing;
	protected float m_fNextFire;
	protected float m_fStallSince;
	protected float m_fStallSaid = -1000;
	protected int m_iFireSaid;
	protected int m_iFireCount;	// fires at the last look: one more starts the calls again

	override void OnPostInit(IEntity owner)
	{
		if (!System.IsConsoleApp())
			SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);
	}

	override void EOnInit(IEntity owner)
	{
		m_Terrain = R3D_TerrainAwarenessComponent.Cast(owner.FindComponent(R3D_TerrainAwarenessComponent));
		m_Stall = R3D_StallWarningComponent.Cast(owner.FindComponent(R3D_StallWarningComponent));
		m_Fires = R3D_EngineFireComponent.Cast(owner.FindComponent(R3D_EngineFireComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		float now = owner.GetWorld().GetWorldTime() / 1000.0;
		if (now < m_fNextStep)
			return;
		m_fNextStep = now + STEP;
		IEntity player = SCR_PlayerController.GetLocalControlledEntity();
		if (!player || CompartmentAccessComponent.GetVehicleIn(player) != owner || !m_Controller || !m_Controller.GetPowerStatus())
			return;
		string word = FindWord(owner, now);
		// "Pull up" does not wait for the end of another word
		if (!word.IsEmpty() && (now >= m_fNextWord || (word == m_sPullUp && m_sLast != m_sPullUp)))
			Say(word, now);
	}

	//! The most urgent word now, empty for none
	protected string FindWord(IEntity owner, float now)
	{
		int fires = CountFires(owner);
		if (fires > m_iFireCount)
		{
			m_iFireSaid = 0;
			m_fNextFire = now;
		}
		m_iFireCount = fires;

		// a gust or the first moment of a spawn in the air is no stall
		if (!m_Stall || m_Stall.GetMargin() >= m_fStallMargin)
			m_fStallSince = now;

		if (m_Terrain && !m_sPullUp.IsEmpty() && (m_Terrain.GetState() == R3D_ETAWSState.PULL_UP || m_Terrain.GetState() == R3D_ETAWSState.FLY_UP))
			return m_sPullUp;
		float hold = STALL_HOLD;
		if (now - m_fStallSaid < STALL_AGAIN)
			hold = STALL_LONG;
		if (!m_sStall.IsEmpty() && now - m_fStallSince >= hold)
			return m_sStall;
		if (fires > 0 && !m_sFire.IsEmpty() && now >= m_fNextFire)
			return m_sFire;
		if (m_Terrain && !m_sAltitude.IsEmpty() && (m_Terrain.GetState() == R3D_ETAWSState.TERRAIN || m_Terrain.GetState() == R3D_ETAWSState.SINK_RATE))
			return m_sAltitude;
		return "";
	}

	protected void Say(string word, float now)
	{
		if (word == m_sStall)
			m_fStallSaid = now;
		if (word == m_sFire)
		{
			m_iFireSaid++;
			if (m_iFireSaid >= m_iFireTimes)
			{
				m_iFireSaid = 0;
				m_fNextFire = now + m_fFireAgain;
				if (m_fFireAgain <= 0)
					m_fNextFire = float.MAX;
			}
		}
		if (m_Sound)
		{
			if (now < m_fNextWord)
				AudioSystem.TerminateSound(m_Playing);
			m_Playing = m_Sound.SoundEvent(word);
		}
		m_sLast = word;
		m_fNextWord = now + m_fRepeat;
	}

	protected int CountFires(IEntity owner)
	{
		if (m_Fires)
			return m_Fires.CountFires();
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(owner);
		if (!damage)
			return 0;
		array<HitZone> zones = {};
		damage.GetAllHitZones(zones);
		foreach (HitZone zone : zones)
		{
			SCR_FlammableHitZone flammable = SCR_FlammableHitZone.Cast(zone);
			if (flammable && flammable.GetFireState() == SCR_EBurningState.BURNING)
				return 1;
		}
		return 0;
	}
}
