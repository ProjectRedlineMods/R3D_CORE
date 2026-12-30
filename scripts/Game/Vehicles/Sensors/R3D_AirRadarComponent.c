//! One thing on the radar screen, as the pilots' machines get it: rounded, never which entity it is
class R3D_AirRadarBlip
{
	int m_iId;				//!< stays the same while the radar knows it
	vector m_vPosition;		//!< world, where it was last seen
	vector m_vVelocity;		//!< level, m/s
	float m_fSeen;			//!< world time here when that arrived, s
	bool m_bTracked;
	bool m_bLocked;
	bool m_bFriend;			//!< answered as a friend (m_bAsksFriends)

	vector GetExpectedPosition(float now)
	{
		return m_vPosition + m_vVelocity * (now - m_fSeen);
	}
}

[ComponentEditorProps(category: "R3D/Radar", description: "Radar carried by an aircraft: finds other aircraft, shows them to the pilots, can track and lock one. Off until the crew switches it on")]
class R3D_AirRadarComponentClass : R3D_RadarComponentClass
{
}

//! Radar of an aircraft. Base system: the aircraft's own mod adds it with its values, the switches (R3D_AirRadarAction) and
//! a screen (R3D_AirRadarScreenComponent). It searches as R3D_RadarComponent does, on the server, and other aircraft hear it
//! on their warning receivers. On top of that:
//! - it works only with electrical power
//! - the search area can stay level with the horizon while the aircraft banks and pitches
//! - with ground behind a target it reaches less far (m_fLookDown)
//! - the crew chooses what it tracks, unless m_bAutoTrack is set. Tracking needs Lock Time above 0
//! The machines of the players in its pilot seats get the contacts after each scan and the tracked one twice a second,
//! 8 bytes each and only when they changed. No other player's machine gets any.
class R3D_AirRadarComponent : R3D_RadarComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Works only while the aircraft has electrical power (ADM_AirplaneControllerComponent)")]
	protected bool m_bNeedsPower;

	[Attribute("1", UIWidgets.CheckBox, "The search area stays level while the aircraft banks and pitches")]
	protected bool m_bLevel;

	[Attribute("0.5", UIWidgets.Slider, "Part of its range left when it looks down at a target with ground behind it", "0 1 0.05")]
	protected float m_fLookDown;

	[Attribute("0", UIWidgets.CheckBox, "Tracks the nearest hostile aircraft by itself. Off: only what the crew chooses")]
	protected bool m_bAutoTrack;

	[Attribute("0", UIWidgets.CheckBox, "Marks aircraft of its own side as friends")]
	protected bool m_bAsksFriends;

	static const int MOST_SENT = 16;
	protected static const float DOWN = -1;			// degrees below the horizon from which it looks down
	protected static const float BEHIND = 20000;	// metres past a target within which ground counts as behind it

	// x and z in steps of 32 m, 11 bits each: -16 to 49 km covers every map
	protected static const float PLACE_STEP = 32;
	protected static const float PLACE_FIRST = -16384;
	protected static const float HEIGHT_STEP = 25;
	protected static const float SPEED_STEP = 10;

	//! two numbers for each contact, see Pack. The same on the server and on the machines of the pilots, see Send
	protected ref array<int> m_aSent = {};
	//! the tracked contact in the same form, empty for none
	protected ref array<int> m_aSentTrack = {};

	protected ADM_AirplaneControllerComponent m_Controller;
	protected ref array<int> m_aPilots = {};		// server: ids of the players in its pilot seats
	protected float m_fScanned;						// server: time of the last scan
	protected float m_fNextFull;
	protected static const float FULL = 12;			// seconds after which everything is sent again, changed or not
	protected bool m_bSendAgain;
	protected ref R3D_RadarContact m_Chosen;		// what the crew chose, null for none
	protected ref R3D_RadarContact m_SentTracked;	// tracked when the list was sent
	protected float m_fReceived;
	protected float m_fTrackReceived;

	//! Where the wind has carried the rain of the weather page at m_RainAt, metres, and where it goes, m/s. Set by the server and
	//! only when the wind changes, so that everyone sees the same rain at any time
	[RplProp()]
	protected vector m_vRain;
	[RplProp()]
	protected vector m_vRainSpeed;
	[RplProp()]
	protected WorldTimestamp m_RainAt;
	protected static vector s_vRain;				// server: the same for all aircraft
	protected static vector s_vRainSpeed;
	protected static WorldTimestamp s_RainAt;
	protected static const float WIND_ALOFT = 3;	// wind up where the rain is, times that near the ground
	protected static const float WIND_CHANGE = 1;	// m/s up there
	protected static const float WIND_EVERY = 10;	// seconds between changes at most

	//------------------------------------------------------------------------------------------------
	static R3D_AirRadarComponent Of(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		return R3D_AirRadarComponent.Cast(aircraft.GetRootParent().FindComponent(R3D_AirRadarComponent));
	}

	bool HasPower()
	{
		return !m_bNeedsPower || (m_Controller && m_Controller.GetPowerStatus());
	}

	//! On every machine: switched on, with power
	bool IsWorking()
	{
		return IsOn() && HasPower();
	}

	bool CanTrack()
	{
		return m_fLockTime > 0;
	}

	//! Search area to each side, degrees
	float GetSide()
	{
		return m_fSide;
	}

	float GetScanTime()
	{
		return m_fScanTime;
	}

	//! On every machine
	vector GetRainDrift()
	{
		return m_vRain + m_vRainSpeed * ServerTime().DiffSeconds(m_RainAt);
	}

	protected static WorldTimestamp ServerTime()
	{
		return ChimeraWorld.CastFrom(GetGame().GetWorld()).GetServerTimestamp();
	}

	//! Degrees from the nose; to one side and back, once across for each scan. The same on every machine
	float GetSweep()
	{
		WorldTimestamp start;
		float side = Math.Min(m_fSide, 180);
		float across = Math.Repeat(ServerTime().DiffSeconds(start) / Math.Max(m_fScanTime, 0.5), 2);
		if (across > 1)
			across = 2 - across;
		return Math.Lerp(-side, side, across);
	}

	//! Server
	protected void MoveRain()
	{
		WorldTimestamp now = ServerTime();
		if (now.Less(s_RainAt))		// another world
		{
			s_vRain = vector.Zero;
			s_vRainSpeed = vector.Zero;
			s_RainAt = now;
		}
		float passed = now.DiffSeconds(s_RainAt);
		TimeAndWeatherManagerEntity weather = ChimeraWorld.CastFrom(GetGame().GetWorld()).GetTimeAndWeatherManager();
		if (weather && passed > WIND_EVERY)
		{
			float from = weather.GetWindDirection() * Math.DEG2RAD;
			vector speed = Vector(-Math.Sin(from), 0, -Math.Cos(from)) * (weather.GetWindSpeed() * WIND_ALOFT);
			bool calmer = speed == vector.Zero && s_vRainSpeed != vector.Zero;	// a small rest would move it for ever
			if (calmer || vector.Distance(speed, s_vRainSpeed) > WIND_CHANGE)
			{
				s_vRain = s_vRain + s_vRainSpeed * passed;
				s_vRainSpeed = speed;
				s_RainAt = now;
			}
		}
		if (m_RainAt.Equals(s_RainAt))
			return;
		m_vRain = s_vRain;
		m_vRainSpeed = s_vRainSpeed;
		m_RainAt = s_RainAt;
		Replication.BumpMe();
	}

	//! Server: track the next contact, the nearest first, then farther out, then the nearest again
	void ChooseNext()
	{
		if (!CanTrack() || !IsWorking() || !Replication.IsServer())
			return;
		vector here = GetOwner().GetOrigin();
		R3D_RadarContact chosen = GetChosen();
		if (!chosen)
			chosen = m_Tracked;
		R3D_RadarContact next, nearest;
		foreach (R3D_RadarContact contact : m_aContacts)
		{
			// only what the last scan found
			if (contact == chosen || !R3D_RadarTargets.IsThere(contact.m_Target) || contact.m_fLastSeen < m_fScanned - 0.1)
				continue;
			if (!nearest || IsFarther(nearest, contact, here))
				nearest = contact;
			if ((!chosen || IsFarther(contact, chosen, here)) && (!next || IsFarther(next, contact, here)))
				next = contact;
		}
		if (!next)
			next = nearest;
		if (!next)
			return;
		DropTrack();
		m_Chosen = next;
	}

	//! Server: stop tracking
	void DropChosen()
	{
		if (!Replication.IsServer())
			return;
		m_Chosen = null;
		DropTrack();
	}

	//! Is a farther away than b? Of two as far, the one with the higher number, so that each gets its turn
	protected static bool IsFarther(R3D_RadarContact a, R3D_RadarContact b, vector from)
	{
		float distA = vector.DistanceSq(a.m_vPosition, from);
		float distB = vector.DistanceSq(b.m_vPosition, from);
		if (distA == distB)
			return a.m_iId > b.m_iId;
		return distA > distB;
	}

	//! The crew's choice while the radar still knows it
	protected R3D_RadarContact GetChosen()
	{
		if (m_Chosen && (!m_aContacts.Contains(m_Chosen) || !R3D_RadarTargets.IsThere(m_Chosen.m_Target)))
			m_Chosen = null;
		return m_Chosen;
	}

	//------------------------------------------------------------------------------------------------
	override protected bool CanWork()
	{
		return HasPower();
	}

	override protected vector GetLookAngles(vector dir)
	{
		if (!m_bLevel)
			return super.GetLookAngles(dir);
		vector nose = GetOwner().VectorToParent(vector.Forward);
		vector angles = dir.VectorToAngles();
		vector heading = nose.VectorToAngles();
		angles[0] = angles[0] - heading[0];
		return angles;
	}

	override protected float GetReach(vector from, vector at)
	{
		if (m_fLookDown >= 1)
			return 1;
		vector dir = vector.Direction(from, at).Normalized();
		if (dir[1] > Math.Sin(DOWN * Math.DEG2RAD))
			return 1;
		// does the line meet the ground soon behind it? By the height there, without a trace
		float height = at[1] - Math.Max(GetOwner().GetWorld().GetSurfaceY(at[0], at[2]), 0);
		if (height > -dir[1] * BEHIND)
			return 1;
		return m_fLookDown;
	}

	//! With a crew that chooses, anything can be tracked: the radar does not know whose it is
	override protected bool IsHostile(IEntity target)
	{
		if (m_bAutoTrack && !(m_Chosen && m_Chosen.m_Target == target))
			return super.IsHostile(target);
		return R3D_RadarTargets.IsThere(target);
	}

	override protected R3D_RadarContact PickContact(notnull array<R3D_RadarContact> hidden)
	{
		R3D_RadarContact chosen = GetChosen();
		if (chosen && !hidden.Contains(chosen))
			return chosen;
		if (!m_bAutoTrack || chosen)
			return null;
		return super.PickContact(hidden);
	}

	//------------------------------------------------------------------------------------------------
	override void SetOn(bool on)
	{
		bool was = IsOn();
		if (on && Replication.IsServer())
			MoveRain();	// before the first picture
		super.SetOn(on);
		if (was == IsOn() || !Replication.IsServer())
			return;
		m_Chosen = null;
		Publish();
		m_aPilots.Clear();	// switched on again, everyone counts as new
	}

	override protected void OnStep(bool scan)
	{
		MoveRain();
		array<int> pilots = {};
		R3D_CrewAccess.GetPilotPlayers(GetOwner(), pilots);
		bool isNew;
		foreach (int pilot : pilots)
		{
			if (!m_aPilots.Contains(pilot))
				isNew = true;
		}
		// who has left the seats keeps no old contacts for when they come back
		array<int> none = {};
		foreach (int gone : m_aPilots)
		{
			if (pilots.Contains(gone))
				continue;
			SendTo(gone, false, none);
			SendTo(gone, true, none);
		}
		m_aPilots.Copy(pilots);
		if (scan)
			m_fScanned = Now();
		if (isNew || Now() >= m_fNextFull || (scan && m_bSendAgain))
		{
			m_fNextFull = Now() + FULL;
			// once more after the next scan: a player who has just joined may not have the aircraft yet
			m_bSendAgain = isNew;
			Publish(true);
			return;
		}
		// another one tracked: the list must have the last known place of the one before
		if (scan || !HasPower() || m_SentTracked != m_Tracked)
			Publish();
		else
			PublishTrack();
	}

	//! Server: the nearest contacts for the pilots, nothing when no player is one. again: also when nothing changed
	protected void Publish(bool again = false)
	{
		m_SentTracked = m_Tracked;
		array<int> list = {};
		if (!m_aPilots.IsEmpty() && IsWorking())
		{
			vector here = GetOwner().GetOrigin();
			array<R3D_RadarContact> left = {};
			foreach (R3D_RadarContact contact : m_aContacts)
			{
				if (R3D_RadarTargets.IsThere(contact.m_Target))
					left.Insert(contact);
			}
			while (!left.IsEmpty() && list.Count() < MOST_SENT * 2)
			{
				int nearest;
				float nearestDist = float.MAX;
				foreach (int i, R3D_RadarContact one : left)
				{
					float dist = vector.DistanceSq(one.m_vPosition, here);
					if (dist >= nearestDist)
						continue;
					nearest = i;
					nearestDist = dist;
				}
				Pack(left[nearest], list);
				left.Remove(nearest);
			}
		}
		if (again || !IsSame(list, m_aSent))
		{
			Receive(false, list);
			Send(false, list);
		}
		PublishTrack(again);
	}

	protected void PublishTrack(bool again = false)
	{
		array<int> list = {};
		if (!m_aPilots.IsEmpty() && IsWorking() && GetTracked())
			Pack(m_Tracked, list);
		if (!again && IsSame(list, m_aSentTrack))
			return;
		Receive(true, list);
		Send(true, list);
	}

	//! Server: to each pilot's machine and to no other
	protected void Send(bool track, notnull array<int> list)
	{
		foreach (int pilot : m_aPilots)
			SendTo(pilot, track, list);
	}

	protected void SendTo(int player, bool track, notnull array<int> list)
	{
		RplComponent rpl = RplComponent.Cast(GetOwner().FindComponent(RplComponent));
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(player));
		// a player on the server itself reads the server's list
		if (rpl && controller && player != SCR_PlayerController.GetLocalPlayerId())
			controller.R3D_SendRadar(rpl.Id(), track, list);
	}

	protected static bool IsSame(array<int> a, array<int> b)
	{
		if (a.Count() != b.Count())
			return false;
		foreach (int i, int value : a)
		{
			if (value != b[i])
				return false;
		}
		return true;
	}

	//! first: id (8 bits), x (11), z (11). second: height (9), course (6), speed (6), tracked, locked, friend (1 each).
	//! The position is where it is expected now: each machine counts on from when the list arrives
	protected void Pack(R3D_RadarContact contact, array<int> list)
	{
		vector at = contact.GetExpectedPosition(Now());
		int x = Math.ClampInt(Math.Round((at[0] - PLACE_FIRST) / PLACE_STEP), 0, 0x7FF);
		int z = Math.ClampInt(Math.Round((at[2] - PLACE_FIRST) / PLACE_STEP), 0, 0x7FF);
		list.Insert((contact.m_iId << 22) | (x << 11) | z);
		vector v = contact.m_vVelocity;
		int height = Math.ClampInt(Math.Round(at[1] / HEIGHT_STEP), 0, 0x1FF);
		int course = Math.Round(Math.Repeat(Math.Atan2(v[0], v[2]) * Math.RAD2DEG, 360) / 360 * 64);
		v[1] = 0;
		int speed = Math.ClampInt(Math.Round(v.Length() / SPEED_STEP), 0, 0x3F);
		int state;
		if (contact == m_Tracked)
			state = 4;
		if (contact == m_Tracked && m_bLocked)
			state |= 2;
		if (m_bAsksFriends && IsFriend(contact.m_Target))
			state |= 1;
		list.Insert((height << 15) | ((course & 0x3F) << 9) | (speed << 3) | state);
	}

	protected R3D_AirRadarBlip Unpack(int first, int second, float seen)
	{
		R3D_AirRadarBlip blip = new R3D_AirRadarBlip();
		blip.m_iId = (first >> 22) & 0xFF;
		// whole numbers first: >> and & do not work inside a float expression
		int x = (first >> 11) & 0x7FF;
		int z = first & 0x7FF;
		int height = (second >> 15) & 0x1FF;
		int turn = (second >> 9) & 0x3F;
		int tens = (second >> 3) & 0x3F;
		blip.m_vPosition = Vector(x * PLACE_STEP + PLACE_FIRST, height * HEIGHT_STEP, z * PLACE_STEP + PLACE_FIRST);
		float course = turn * Math.PI2 / 64;
		float speed = tens * SPEED_STEP;
		blip.m_vVelocity = Vector(Math.Sin(course) * speed, 0, Math.Cos(course) * speed);
		blip.m_bTracked = (second & 4) != 0;
		blip.m_bLocked = (second & 2) != 0;
		blip.m_bFriend = (second & 1) != 0;
		blip.m_fSeen = seen;
		return blip;
	}

	protected bool IsFriend(IEntity target)
	{
		Faction own = SCR_FactionManager.SGetFaction(GetOwner());
		Faction other = SCR_FactionManager.SGetFaction(target);
		return own && other && (own == other || own.IsFactionFriendly(other));
	}

	//------------------------------------------------------------------------------------------------
	//! A new list, on the server and on the machine of a pilot
	void Receive(bool track, notnull array<int> list)
	{
		if (track)
		{
			m_aSentTrack.Copy(list);
			m_fTrackReceived = Now();
			return;
		}
		m_aSent.Copy(list);
		m_fReceived = Now();
	}

	//! On the machine of a player in a pilot seat: everything on the screen, the nearest first. Empty on any other
	void GetBlips(notnull array<ref R3D_AirRadarBlip> blips)
	{
		blips.Clear();
		if (!IsWorking() || !R3D_CrewAccess.IsPilot(GetOwner(), SCR_PlayerController.GetLocalControlledEntity()))
			return;
		R3D_AirRadarBlip tracked;
		if (m_aSentTrack.Count() == 2)
			tracked = Unpack(m_aSentTrack[0], m_aSentTrack[1], m_fTrackReceived);
		for (int i = 0; i + 1 < m_aSent.Count(); i += 2)
		{
			R3D_AirRadarBlip blip = Unpack(m_aSent[i], m_aSent[i + 1], m_fReceived);
			if (tracked && blip.m_iId == tracked.m_iId)
			{
				blip = tracked;
				tracked = null;
			}
			else
			{
				blip.m_bTracked = false;	// the list may be older than the end of the track
				blip.m_bLocked = false;
			}
			blips.Insert(blip);
		}
		if (tracked)
			blips.Insert(tracked);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
	}
}

modded class SCR_PlayerController
{
	//! Server: the radar's list for this player's machine only
	void R3D_SendRadar(RplId aircraft, bool track, notnull array<int> list)
	{
		Rpc(R3D_RpcDo_Radar, aircraft, track, list);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void R3D_RpcDo_Radar(RplId aircraft, bool track, array<int> list)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(aircraft));
		if (!rpl || !list)
			return;
		R3D_AirRadarComponent radar = R3D_AirRadarComponent.Of(rpl.GetEntity());
		if (radar)
			radar.Receive(track, list);
	}
}
