//! One source the receiver hears (server)
class R3D_RadarWarningSource
{
	IEntity m_Source;
	int m_iId;
	vector m_vPlace;		//!< where it was at the last report
	float m_fStrength;		//!< 0..1
	ref array<float> m_aUntil = {0, 0, 0, 0, 0};	//!< by R3D_ERadarWarning: holds until this world time, s

	R3D_ERadarWarning GetLevel(float now)
	{
		for (int i = R3D_ERadarWarning.INCOMING; i > R3D_ERadarWarning.NONE; i--)
		{
			if (m_aUntil[i] > now)
				return i;
		}
		return R3D_ERadarWarning.NONE;
	}
}

//! One warning as the crew gets it: a direction and how urgent, never who or where exactly
class R3D_RadarWarningSign
{
	int m_iId;					//!< stays the same while the source is heard
	R3D_ERadarWarning m_eLevel;
	float m_fBearing;			//!< compass bearing of the source, degrees
	float m_fSide;				//!< the same from the aircraft's nose, -180..180, right is positive
	float m_fStrength;			//!< 0..1, 1: close
}

[ComponentEditorProps(category: "R3D/Radar", description: "Radar warning receiver: tells the pilot that a radar searches for, tracks or has locked on to the aircraft")]
class R3D_RadarWarningReceiverComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Radar warning receiver of an aircraft. Base system: each aircraft mod adds it and sets its sounds and display.
//! The server collects what radars and other mods report (R3D_RadarWarning). While a player flies the aircraft it also
//! watches for guided projectiles. The machine flying the aircraft gets only this list: direction to a few degrees,
//! strength in steps and level, for the eight most urgent. No other player's machine gets anything.
//! There it sets the signals RadarWarning (R3D_ERadarWarning, 0: nothing), RadarWarningSide (degrees from the nose, right
//! positive) and RadarWarningStrength (0..1) for the most urgent one, plays the sounds, and GetSigns() gives a display them all.
class R3D_RadarWarningReceiverComponent : R3D_AircraftFrameComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Works only while the aircraft has electrical power (ADM_AirplaneControllerComponent). Off for an aircraft without that component")]
	protected bool m_bNeedsPower;

	[Attribute("1", UIWidgets.CheckBox, "Warns of guided projectiles in flight too (the server can switch this off: $profile:R3D/Radar.json)")]
	protected bool m_bIncoming;

	[Attribute("", UIWidgets.EditBox, "Sound event when a new source is heard; empty for none")]
	protected string m_sNewSound;

	[Attribute("", UIWidgets.EditBox, "Sound event, repeated, while a radar tracks the aircraft; empty for none")]
	protected string m_sTrackSound;

	[Attribute("", UIWidgets.EditBox, "Sound event, repeated, while a radar has locked on; empty for none")]
	protected string m_sLockSound;

	[Attribute("", UIWidgets.EditBox, "Sound event, repeated, while a guided projectile is on its way; empty for the lock sound")]
	protected string m_sIncomingSound;

	[Attribute("1.5", UIWidgets.EditBox, "Seconds between repeats: tracked", params: "0.1 30")]
	protected float m_fTrackRepeat;

	[Attribute("0.6", UIWidgets.EditBox, "Seconds between repeats: locked", params: "0.1 30")]
	protected float m_fLockRepeat;

	[Attribute("0.3", UIWidgets.EditBox, "Seconds between repeats: incoming", params: "0.1 30")]
	protected float m_fIncomingRepeat;

	protected static const int MOST = 8;
	protected static const int MOST_HEARD = 32;	// a faulty mod must not fill the list
	protected static const float STEP = 0.25;

	//! strongest first: id (8 bits), bearing (8), strength (3), level (3)
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected ref array<int> m_aSent = {};
	//! Another number after every change of pilot, so that a new pilot's machine gets the list even when it stayed the same
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected int m_iSeat;

	// server
	protected ref array<ref R3D_RadarWarningSource> m_aSources = {};
	protected ref R3D_IncomingWatch m_Watch;
	protected int m_iNextId;
	protected int m_iPilot;		// player id, 0: no player flies it
	protected bool m_bReadFramework;

	// the crew's machine
	protected ref array<ref R3D_RadarWarningSign> m_aSigns = {};
	protected ref array<int> m_aHeard = {};
	protected ADM_AirplaneControllerComponent m_Controller;
	protected SignalsManagerComponent m_Signals;
	protected SoundComponent m_Sound;
	protected int m_iLevelSignal = -1;
	protected int m_iSideSignal = -1;
	protected int m_iStrengthSignal = -1;
	protected float m_fNextUpdate;
	protected float m_fNextSound;
	protected R3D_ERadarWarning m_eSounded;

	//------------------------------------------------------------------------------------------------
	//! The receiver of an aircraft, found from any part of it; null for none
	static R3D_RadarWarningReceiverComponent Of(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		return R3D_RadarWarningReceiverComponent.Cast(aircraft.GetRootParent().FindComponent(R3D_RadarWarningReceiverComponent));
	}

	//! Has power, or needs none, and the aircraft is not destroyed
	bool IsWorking()
	{
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(GetOwner());
		if (damage && damage.GetState() == EDamageState.DESTROYED)
			return false;
		return !m_bNeedsPower || (m_Controller && m_Controller.GetPowerStatus());
	}

	//! Server: the player flying it, 0 for none
	protected int GetPilotPlayer()
	{
		Vehicle vehicle = Vehicle.Cast(GetOwner());
		if (!vehicle)
			return 0;
		IEntity pilot = vehicle.GetPilot();
		if (!pilot)
			return 0;
		return GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(pilot);
	}

	//------------------------------------------------------------------------------------------------
	//! Server, through R3D_RadarWarning.Report
	bool Hear(notnull IEntity source, R3D_ERadarWarning level, float strength, float seconds)
	{
		if (!Replication.IsServer() || level <= R3D_ERadarWarning.NONE || level > R3D_ERadarWarning.INCOMING || !IsWorking())
			return false;
		if (strength < 0)
			strength = 1 - vector.Distance(source.GetOrigin(), GetOwner().GetOrigin()) / 15000;
		strength = Math.Clamp(strength, 0, 1);
		R3D_RadarWarningSource heard;
		foreach (R3D_RadarWarningSource known : m_aSources)
		{
			if (known.m_Source != source)
				continue;
			heard = known;
			break;
		}
		if (!heard)
		{
			if (m_aSources.Count() >= MOST_HEARD && !DropLesser(level + strength * 0.9))
				return false;
			heard = new R3D_RadarWarningSource();
			heard.m_Source = source;
			heard.m_iId = NewId();
			m_aSources.Insert(heard);
		}
		heard.m_vPlace = source.GetOrigin();
		heard.m_fStrength = strength;
		heard.m_aUntil[level] = Math.Max(heard.m_aUntil[level], Now() + Math.Clamp(seconds, 0.5, 30));
		return true;
	}

	//! Makes room: drops the least urgent source, if it is less urgent than this. urgency: the level, and by strength within it
	protected bool DropLesser(float urgency)
	{
		float now = Now();
		int least = -1;
		foreach (int i, R3D_RadarWarningSource known : m_aSources)
		{
			float its = known.GetLevel(now);
			if (!known.m_Source)
				its = 0;
			else if (its > 0)
				its += known.m_fStrength * 0.9;
			if (its >= urgency)
				continue;
			urgency = its;
			least = i;
		}
		if (least == -1)
			return false;
		m_aSources.Remove(least);
		return true;
	}

	//! 0..255, one no other source has now
	protected int NewId()
	{
		bool taken = true;
		while (taken)
		{
			m_iNextId = (m_iNextId + 1) & 0xFF;
			taken = false;
			foreach (R3D_RadarWarningSource known : m_aSources)
			{
				if (known.m_iId == m_iNextId)
					taken = true;
			}
		}
		return m_iNextId;
	}

	protected float Now()
	{
		return GetGame().GetWorld().GetWorldTime() * 0.001;
	}

	protected void Step()
	{
		float now = Now();
		int pilot = GetPilotPlayer();
		if (pilot != m_iPilot)
		{
			m_iPilot = pilot;
			m_iSeat++;
			m_Watch.Reset();
			Replication.BumpMe();
		}
		if (!IsWorking())
		{
			m_Watch.Reset();
			if (m_aSources.IsEmpty() && m_aSent.IsEmpty())
				return;
			m_aSources.Clear();
			Send(now);
			return;
		}
		// nobody to warn: the search below is left out. What radars report is kept, it costs nothing until one does.
		if (IsWatched())
			Watch(now);
		if (m_aSources.IsEmpty() && m_aSent.IsEmpty())
			return;
		for (int i = m_aSources.Count() - 1; i >= 0; i--)
		{
			if (!m_aSources[i].m_Source || m_aSources[i].GetLevel(now) == R3D_ERadarWarning.NONE)
				m_aSources.Remove(i);
		}
		Send(now);
	}

	protected bool IsWatched()
	{
		return m_iPilot > 0 || m_bWatchAlways;
	}
	protected bool m_bWatchAlways;

	//! Server: look for guided projectiles without a player at the controls too (R3D_DecoyFlareComponent, for AI crews)
	void WatchWithoutPlayer(bool on)
	{
		if (on && !IsWatched() && m_Watch)
			m_Watch.Reset();	// what it saw before it was switched off has passed
		m_bWatchAlways = on;
	}

	//! Server: the guided projectiles on their way to the aircraft now
	void GetIncoming(notnull array<IEntity> rounds)
	{
		if (m_Watch && IsWatched() && IsWorking())
			m_Watch.GetHoming(rounds);
	}

	//! What is not reported by itself
	protected void Watch(float now)
	{
		m_bReadFramework = !m_bReadFramework;
		if (m_bReadFramework)
			R3D_RadarFrameworkBridge.Read(GetOwner());
		R3D_RadarSettings settings = R3D_RadarSettings.Get();
		// flares need to know what is coming also where the server has the warning switched off
		if (m_bIncoming && (settings.m_bIncomingWarning || m_bWatchAlways))
			m_Watch.Look(now, settings.m_fIncomingRange, settings.m_bIncomingWarning);
		else if (m_Watch)
			m_Watch.Reset();	// nothing old when it is switched on again
	}

	//! Sent only when something changed
	protected void Send(float now)
	{
		array<int> list = {};
		foreach (R3D_RadarWarningSource source : m_aSources)
		{
			vector to = source.m_vPlace - GetOwner().GetOrigin();
			int bearing = Math.Round(Math.Repeat(Math.Atan2(to[0], to[2]) * Math.RAD2DEG, 360) / 360 * 256);
			int strength = Math.Round(source.m_fStrength * 7);
			int level = source.GetLevel(now);
			list.Insert((level << 19) | (strength << 16) | ((bearing & 0xFF) << 8) | source.m_iId);
		}
		list.Sort(true);	// level, then strength
		if (list.Count() > MOST)
			list.Resize(MOST);
		bool same = list.Count() == m_aSent.Count();
		for (int i = 0; same && i < list.Count(); i++)
		{
			same = list[i] == m_aSent[i];
		}
		if (same)
			return;
		m_aSent.Copy(list);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! On the crew's machine: every warning, the most urgent first. Do not change the list.
	array<ref R3D_RadarWarningSign> GetSigns()
	{
		return m_aSigns;
	}

	//! On the crew's machine: the most urgent warning, null for none
	R3D_RadarWarningSign GetWorst()
	{
		if (m_aSigns.IsEmpty())
			return null;
		return m_aSigns[0];
	}

	//! The list as it was sent, on any machine (for tests)
	int GetSentCount()
	{
		return m_aSent.Count();
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (m_aSent.IsEmpty() && m_aSigns.IsEmpty() && m_aHeard.IsEmpty())
			return;
		float now = Now();
		if (now < m_fNextUpdate)
			return;
		m_fNextUpdate = now + 0.1;
		ReadSigns(owner);
		SetSignals();
		PlaySounds(now);
	}

	protected void ReadSigns(IEntity owner)
	{
		m_aSigns.Clear();
		if (m_aSent.IsEmpty() || !IsWorking() || !IsLocalPlayerFlying(owner))
			return;
		vector nose = owner.VectorToParent(vector.Forward);
		float heading = Math.Atan2(nose[0], nose[2]) * Math.RAD2DEG;
		foreach (int sent : m_aSent)
		{
			R3D_RadarWarningSign sign = new R3D_RadarWarningSign();
			sign.m_iId = sent & 0xFF;
			int bearing = (sent >> 8) & 0xFF;
			int strength = (sent >> 16) & 7;
			sign.m_fBearing = bearing * 360.0 / 256;
			sign.m_fStrength = strength / 7.0;
			sign.m_eLevel = (sent >> 19) & 7;
			sign.m_fSide = Math.Repeat(sign.m_fBearing - heading + 180, 360) - 180;
			m_aSigns.Insert(sign);
		}
	}

	//! A server that also plays has the list of every aircraft: it may use only that of the one its player flies
	static bool IsLocalPlayerFlying(IEntity owner)
	{
		Vehicle vehicle = Vehicle.Cast(owner);
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		return vehicle && me && vehicle.GetPilot() == me;
	}

	protected void SetSignals()
	{
		if (!m_Signals)
			return;
		float level, side, strength;
		R3D_RadarWarningSign worst = GetWorst();
		if (worst)
		{
			level = worst.m_eLevel;
			side = worst.m_fSide;
			strength = worst.m_fStrength;
		}
		m_Signals.SetSignalValue(m_iLevelSignal, level);
		m_Signals.SetSignalValue(m_iSideSignal, side);
		m_Signals.SetSignalValue(m_iStrengthSignal, strength);
	}

	protected void PlaySounds(float now)
	{
		R3D_RadarWarningSign worst = GetWorst();
		bool isNew;
		array<int> heard = {};
		foreach (R3D_RadarWarningSign sign : m_aSigns)
		{
			heard.Insert(sign.m_iId);
			if (!m_aHeard.Contains(sign.m_iId))
				isNew = true;
		}
		m_aHeard = heard;
		if (!m_Sound)
			return;
		if (isNew)
			Play(m_sNewSound);
		if (!worst)
		{
			m_eSounded = R3D_ERadarWarning.NONE;
			return;
		}
		// a more urgent one does not wait for the last repeat
		if (now < m_fNextSound && worst.m_eLevel <= m_eSounded)
			return;
		m_eSounded = worst.m_eLevel;
		switch (worst.m_eLevel)
		{
			case R3D_ERadarWarning.TRACK:
				Play(m_sTrackSound);
				m_fNextSound = now + m_fTrackRepeat;
				break;
			case R3D_ERadarWarning.LOCK:
				Play(m_sLockSound);
				m_fNextSound = now + m_fLockRepeat;
				break;
			case R3D_ERadarWarning.INCOMING:
				if (m_sIncomingSound.IsEmpty())
					Play(m_sLockSound);
				else
					Play(m_sIncomingSound);
				m_fNextSound = now + m_fIncomingRepeat;
				break;
		}
	}

	protected void Play(string soundEvent)
	{
		if (!soundEvent.IsEmpty())
			m_Sound.SoundEvent(soundEvent);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame() || !GetGame().InPlayMode())
			return;
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		if (Replication.IsServer())
		{
			m_Watch = new R3D_IncomingWatch(owner);
			GetGame().GetCallqueue().CallLater(Step, STEP * 1000, true);
		}
		if (System.IsConsoleApp())
			return;
		m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (m_Signals)
		{
			m_iLevelSignal = m_Signals.AddOrFindSignal("RadarWarning");
			m_iSideSignal = m_Signals.AddOrFindSignal("RadarWarningSide");
			m_iStrengthSignal = m_Signals.AddOrFindSignal("RadarWarningStrength");
		}
		SetEventMask(owner, EntityEvent.FRAME);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Step);
		super.OnDelete(owner);
	}
}
