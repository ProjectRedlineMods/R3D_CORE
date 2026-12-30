//! One thing a radar has found
class R3D_RadarContact
{
	IEntity m_Target;		//!< null once it is gone
	vector m_vPosition;		//!< where it was last seen, world
	vector m_vVelocity;		//!< how it moved then, m/s
	float m_fFirstSeen;		//!< world time, s
	float m_fLastSeen;		//!< world time, s
	int m_iScans;			//!< scans that found it
	int m_iId;				//!< 0..255, stays the same while it is known

	//! Where it would be now if it went on as last seen
	vector GetExpectedPosition(float now)
	{
		return m_vPosition + m_vVelocity * (now - m_fLastSeen);
	}
}

void R3D_RadarScanMethod(R3D_RadarComponent radar);
typedef func R3D_RadarScanMethod;

[ComponentEditorProps(category: "R3D/Radar", description: "Radar: finds aircraft in its search area, can track and lock one. Off until switched on")]
class R3D_RadarComponentClass : ScriptComponentClass
{
}

//! A radar on a building, a vehicle or an aircraft. The server does all the work, and it costs nothing while it is off.
//! Search: once every scan, a target (R3D_RadarTargets) is found inside the search area, near enough for its size, far
//! enough above the ground and with nothing solid in between. A contact not seen again is kept for m_fMemory seconds.
//! Tracking, with m_fLockTime above 0: the nearest hostile contact found m_iTrackScans times is tracked, and locked once it
//! has been in view for m_fLockTime. One at a time.
//! What it does to an aircraft is reported to that aircraft's warning receiver (R3D_RadarWarning). A receiver hears a
//! radar from farther away than the radar finds the aircraft (m_fHeardRange).
//! Server: SetOn(), GetContacts(), GetLocked(), GetOnScan(). Contacts are never sent to players.
class R3D_RadarComponent : ScriptComponent
{
	[Attribute("0 0 0", UIWidgets.EditBox, "Place of the antenna, model space. Clear of the radar's own model")]
	protected vector m_vAntenna;

	[Attribute("10000", UIWidgets.EditBox, "Range for a target of size 1, metres", params: "0 inf")]
	protected float m_fRange;

	[Attribute("1.5", UIWidgets.EditBox, "Warning receivers hear it this many times farther than its range", params: "1 inf")]
	protected float m_fHeardRange;

	[Attribute("180", UIWidgets.EditBox, "Search area to each side of straight ahead, degrees (180: all round)", params: "0 180")]
	protected float m_fSide;

	[Attribute("-5", UIWidgets.EditBox, "Lowest look angle, degrees", params: "-90 90")]
	protected float m_fDown;

	[Attribute("60", UIWidgets.EditBox, "Highest look angle, degrees", params: "-90 90")]
	protected float m_fUp;

	[Attribute("4", UIWidgets.EditBox, "Seconds between scans", params: "0.5 60")]
	protected float m_fScanTime;

	[Attribute("12", UIWidgets.EditBox, "Seconds a contact is kept after it was last seen", params: "0 inf")]
	protected float m_fMemory;

	[Attribute("30", UIWidgets.EditBox, "A target lower than this above the ground is not found, metres (0: any height)", params: "0 inf")]
	protected float m_fMinHeight;

	[Attribute("2", UIWidgets.EditBox, "Scans that must have found a contact before it can be tracked", params: "1 100")]
	protected int m_iTrackScans;

	[Attribute("0", UIWidgets.EditBox, "Seconds of tracking until it locks on (0: a search radar, it never tracks or locks)", params: "0 inf")]
	protected float m_fLockTime;

	[Attribute("2", UIWidgets.EditBox, "Seconds out of view until tracking or lock is lost", params: "0 inf")]
	protected float m_fLockMemory;

	[Attribute("0", UIWidgets.CheckBox, "On from the start")]
	protected bool m_bStartsOn;

	protected static const float STEP = 0.5;	// seconds between looks at the tracked contact
	protected static const int MOST_CONTACTS = 128;	// more are not kept; ids go to 255
	protected static const int MOST_TRIED = 5;		// contacts looked at in one step for one to track

	[RplProp()]
	protected bool m_bOn;
	protected float m_fNextScan;
	protected ref array<ref R3D_RadarContact> m_aContacts = {};
	protected ref R3D_RadarContact m_Tracked;
	protected float m_fTrackedSince;
	protected bool m_bLocked;
	protected IEntity m_LookedAt;	// for the trace filter
	protected float m_fTrackSeen;	// the tracked one was last in sight
	protected bool m_bHidden;		// and has been out of it since
	protected ref ScriptInvokerBase<R3D_RadarScanMethod> m_OnScan;
	protected int m_iNextId;

	//------------------------------------------------------------------------------------------------
	//! Server: switch it on or off. Off forgets every contact.
	void SetOn(bool on)
	{
		if (on == m_bOn || !Replication.IsServer())
			return;
		if (on && IsDestroyed())
			return;
		m_bOn = on;
		Replication.BumpMe();
		if (on)
		{
			// radars switched on together do not all scan in the same frame
			m_fNextScan = Now() + Math.RandomFloat(0, m_fScanTime);
			GetGame().GetCallqueue().CallLater(Begin, Math.RandomInt(0, STEP * 1000), false);
			return;
		}
		GetGame().GetCallqueue().Remove(Begin);
		GetGame().GetCallqueue().Remove(Step);
		m_aContacts.Clear();
		DropTrack();
		if (m_OnScan)
			m_OnScan.Invoke(this);
	}

	//! On every machine
	bool IsOn()
	{
		return m_bOn;
	}

	//! Server: what it has found, the oldest contact first. Do not change the list.
	array<ref R3D_RadarContact> GetContacts()
	{
		return m_aContacts;
	}

	//! Server: what it tracks or has locked, null for nothing
	IEntity GetTracked()
	{
		if (!m_Tracked || !R3D_RadarTargets.IsThere(m_Tracked.m_Target))
			return null;
		return m_Tracked.m_Target;
	}

	//! Server: what it has locked on to, null for nothing
	IEntity GetLocked()
	{
		if (!m_bLocked)
			return null;
		return GetTracked();
	}

	//! Server: called after every scan and when it is switched off
	ScriptInvokerBase<R3D_RadarScanMethod> GetOnScan()
	{
		if (!m_OnScan)
			m_OnScan = new ScriptInvokerBase<R3D_RadarScanMethod>();
		return m_OnScan;
	}

	//------------------------------------------------------------------------------------------------
	bool IsDestroyed()
	{
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(GetOwner());
		return damage && damage.GetState() == EDamageState.DESTROYED;
	}

	protected float Now()
	{
		return GetGame().GetWorld().GetWorldTime() * 0.001;
	}

	protected void Begin()
	{
		GetGame().GetCallqueue().CallLater(Step, STEP * 1000, true);
	}

	protected void Step()
	{
		if (IsDestroyed())
		{
			SetOn(false);
			return;
		}
		float now = Now();
		if (!CanWork())
		{
			bool knew = !m_aContacts.IsEmpty();
			m_aContacts.Clear();
			DropTrack();
			if (knew)
			{
				if (m_OnScan)
					m_OnScan.Invoke(this);
			}
			OnStep(false);
			return;
		}
		bool scan = now >= m_fNextScan;
		if (scan)
		{
			m_fNextScan = now + m_fScanTime;
			Scan(now);
		}
		if (m_fLockTime > 0)
			Track(now);
		OnStep(scan);
		if (scan && m_OnScan)
			m_OnScan.Invoke(this);
	}

	//! Server: false keeps it switched on but idle, e.g. without electrical power
	protected bool CanWork()
	{
		return true;
	}

	//! Server: after every look, scan: a whole scan was made in it
	protected void OnStep(bool scan)
	{
	}

	protected void Scan(float now)
	{
		for (int gone = m_aContacts.Count() - 1; gone >= 0; gone--)
		{
			if (!R3D_RadarTargets.IsThere(m_aContacts[gone].m_Target))
				m_aContacts.RemoveOrdered(gone);
		}
		float strength;
		foreach (IEntity target : R3D_RadarTargets.GetAll())
		{
			bool found = Look(target, strength);
			if (strength > 0)
				R3D_RadarWarning.Report(target, GetOwner(), R3D_ERadarWarning.SEARCH, strength, m_fScanTime + 1);
			if (found)
				Found(target, now);
		}
		// after the search, so that one found again stays the same contact
		for (int i = m_aContacts.Count() - 1; i >= 0; i--)
		{
			// the tracked one stays known as long as it is tracked
			if (m_aContacts[i] != m_Tracked && now - m_aContacts[i].m_fLastSeen > m_fMemory)
				m_aContacts.RemoveOrdered(i);
		}
	}

	protected void Found(IEntity target, float now)
	{
		R3D_RadarContact contact;
		foreach (R3D_RadarContact known : m_aContacts)
		{
			if (known.m_Target != target)
				continue;
			contact = known;
			break;
		}
		if (!contact)
		{
			if (m_aContacts.Count() >= MOST_CONTACTS)
				return;
			contact = new R3D_RadarContact();
			contact.m_Target = target;
			contact.m_fFirstSeen = now;
			contact.m_fLastSeen = now;
			contact.m_iId = NewId();
			m_aContacts.Insert(contact);
		}
		// missed for longer than it is kept: found anew
		if (now - contact.m_fLastSeen > Math.Max(m_fMemory, m_fScanTime + STEP))
			contact.m_iScans = 0;
		contact.m_iScans++;
		Seen(contact, now);
	}

	//! One no other contact has now
	protected int NewId()
	{
		bool taken = true;
		while (taken)
		{
			m_iNextId = (m_iNextId + 1) & 0xFF;
			taken = false;
			foreach (R3D_RadarContact known : m_aContacts)
			{
				if (known.m_iId == m_iNextId)
					taken = true;
			}
		}
		return m_iNextId;
	}

	protected void Seen(R3D_RadarContact contact, float now)
	{
		contact.m_vPosition = R3D_RadarTargets.GetCentre(contact.m_Target);
		contact.m_vVelocity = vector.Zero;
		Physics ph = contact.m_Target.GetPhysics();
		if (ph)
			contact.m_vVelocity = ph.GetVelocity();
		contact.m_fLastSeen = now;
	}

	//------------------------------------------------------------------------------------------------
	protected void DropTrack()
	{
		m_Tracked = null;
		m_bLocked = false;
		m_bHidden = false;
	}

	protected void Track(float now)
	{
		// hidden for too long, even if it is back in sight now
		if (m_Tracked && (!IsHostile(m_Tracked.m_Target) || (m_bHidden && now - m_fTrackSeen > m_fLockMemory)))
			DropTrack();
		float strength;
		array<R3D_RadarContact> hidden = {};
		if (m_Tracked && !Look(m_Tracked.m_Target, strength))
		{
			m_bHidden = true;
			if (now - m_fTrackSeen <= m_fLockMemory)
				return;
			hidden.Insert(m_Tracked);
			DropTrack();
		}
		while (!m_Tracked && hidden.Count() < MOST_TRIED)
		{
			R3D_RadarContact next = PickContact(hidden);
			if (!next)
				return;
			if (!Look(next.m_Target, strength))
			{
				hidden.Insert(next);	// since the last scan
				continue;
			}
			m_Tracked = next;
			m_fTrackedSince = now;
		}
		if (!m_Tracked)
			return;
		m_bHidden = false;
		m_fTrackSeen = now;
		Seen(m_Tracked, now);
		if (now - m_fTrackedSince >= m_fLockTime)
			m_bLocked = true;
		R3D_ERadarWarning level = R3D_ERadarWarning.TRACK;
		if (m_bLocked)
			level = R3D_ERadarWarning.LOCK;
		R3D_RadarWarning.Report(m_Tracked.m_Target, GetOwner(), level, strength, STEP + 1);
	}

	//! The nearest hostile contact seen often enough and lately
	protected R3D_RadarContact PickContact(notnull array<R3D_RadarContact> hidden)
	{
		R3D_RadarContact best;
		float bestDist;
		foreach (R3D_RadarContact contact : m_aContacts)
		{
			if (contact.m_iScans < m_iTrackScans || hidden.Contains(contact) || Now() - contact.m_fLastSeen > m_fScanTime + STEP || !IsHostile(contact.m_Target))
				continue;
			float dist = vector.DistanceSq(contact.m_vPosition, GetOwner().GetOrigin());
			if (best && dist >= bestDist)
				continue;
			best = contact;
			bestDist = dist;
		}
		return best;
	}

	//! A radar of no faction tracks aircraft of any faction. An aircraft of no faction (nobody aboard) is left alone.
	protected bool IsHostile(IEntity target)
	{
		if (!R3D_RadarTargets.IsThere(target))
			return false;
		Faction other = SCR_FactionManager.SGetFaction(target);
		if (!other)
			return false;
		Faction own = SCR_FactionManager.SGetFaction(GetOwner());
		return !own || own.IsFactionEnemy(other) || other.IsFactionEnemy(own);
	}

	//------------------------------------------------------------------------------------------------
	//! Can it find this target now? The cheap checks first, the look through the world last.
	//! strength: how loud the radar is at the target, 0 (not heard) to 1 (close)
	protected bool Look(IEntity target, out float strength)
	{
		strength = 0;
		IEntity owner = GetOwner();
		if (!R3D_RadarTargets.IsThere(target) || target.GetRootParent() == owner.GetRootParent())
			return false;
		vector from = owner.CoordToParent(m_vAntenna);
		vector at = R3D_RadarTargets.GetCentre(target);
		float dist = vector.Distance(from, at);
		float range = m_fRange * Math.Pow(R3D_RadarTargets.GetSizeFrom(target, from), 0.25) * GetReach(from, at);
		float heard = m_fRange * m_fHeardRange;
		if (dist > Math.Max(range, heard))
			return false;
		vector angles = GetLookAngles(at - from);
		if (Math.AbsFloat(HalfTurn(angles[0])) > m_fSide)
			return false;
		float up = HalfTurn(angles[1]);
		if (up < m_fDown || up > m_fUp)
			return false;

		TraceParam trace = new TraceParam();
		trace.Start = from;
		trace.End = at;
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		m_LookedAt = target.GetRootParent();
		float clear = owner.GetWorld().TraceMove(trace, IsInTheWay);
		m_LookedAt = null;
		if (clear < 1)
			return false;

		if (dist < heard)
			strength = 1 - dist / heard;
		if (dist > range)
			return false;
		return m_fMinHeight <= 0 || at[1] - Math.Max(owner.GetWorld().GetSurfaceY(at[0], at[2]), 0) >= m_fMinHeight;
	}

	//! Yaw and pitch of a world direction from the middle of the search area, degrees
	protected vector GetLookAngles(vector dir)
	{
		return GetOwner().VectorToLocal(dir).VectorToAngles();
	}

	//! Part of its range it reaches from one place to another, 1: all of it
	protected float GetReach(vector from, vector at)
	{
		return 1;
	}

	protected bool IsInTheWay(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		IEntity root = e.GetRootParent();
		return root != m_LookedAt && root != GetOwner().GetRootParent();
	}

	//! Degrees as -180..180
	protected float HalfTurn(float angle)
	{
		return Math.Repeat(angle + 180, 360) - 180;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT);
	}

	override void EOnInit(IEntity owner)
	{
		if (m_bStartsOn && GetGame().InPlayMode())
			SetOn(true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(Begin);
			GetGame().GetCallqueue().Remove(Step);
		}
		super.OnDelete(owner);
	}
}
