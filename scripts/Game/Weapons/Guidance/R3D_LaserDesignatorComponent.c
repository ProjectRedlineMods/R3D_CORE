//------------------------------------------------------------------------------------------------
//! An aircraft's laser designator (the Su-25's Klen-PS and the like), the guidance source of its laser-homing rounds.
//! Idle, the laser looks along a fixed boresight line: the pilot flies the HUD's aiming mark onto the target
//! (R3D_HUDLaserMark draws it where that line meets the world). When a laser-homing round leaves the aircraft the
//! server takes the point under the mark at that moment and holds the laser on it: a point of the world, or the
//! vehicle that was hit there, followed as it moves. The spot is held while it stays inside the designator's gimbal
//! limits, in sight of the aircraft and in range, and a round is in flight; then the laser goes off. Rounds launched
//! while it is on home on the same spot.
//! Server-authoritative: the spot is chosen, checked and dropped on the server and replicated (RplProps); every
//! machine resolves the same point for its copies of the rounds. No input action: firing designates.
class R3D_LaserDesignatorComponentClass : R3D_GuidanceSourceComponentClass
{
}

class R3D_LaserDesignatorComponent : R3D_GuidanceSourceComponent
{
	[Attribute("0 1 5", UIWidgets.Coords, "Laser window, model space")]
	vector m_vOrigin;

	[Attribute("-3", UIWidgets.EditBox, "Boresight line: elevation from the nose line, degrees (negative: down)")]
	float m_fBoresightElevation;

	[Attribute("12", UIWidgets.EditBox, "Gimbal limit left and right of the nose line, degrees")]
	float m_fAzimuthLimit;

	[Attribute("6", UIWidgets.EditBox, "Gimbal limit above the nose line, degrees")]
	float m_fElevationUp;

	[Attribute("30", UIWidgets.EditBox, "Gimbal limit below the nose line, degrees")]
	float m_fElevationDown;

	[Attribute("3", UIWidgets.EditBox, "The HUD mark warns when the spot is this close to a gimbal limit, degrees")]
	float m_fLimitWarning;

	[Attribute("7000", UIWidgets.EditBox, "Longest range the spot is taken and held at, m")]
	float m_fMaxRange;

	[Attribute("3", UIWidgets.EditBox, "The laser stays on this long after its last round is gone, s")]
	float m_fHoldAfterRounds;

	[Attribute("0.1", UIWidgets.EditBox, "Interval of the server's checks of the held spot, s")]
	float m_fCheckInterval;

	[RplProp()]
	protected bool m_bActive;

	//! World point, or the point in m_TargetId's entity space
	[RplProp()]
	protected vector m_vSpot;

	[RplProp(onRplName: "OnTargetReplicated")]
	protected RplId m_TargetId = RplId.Invalid();

	protected IEntity m_Target;
	protected vector m_vLastTargetPos;
	protected vector m_vTargetVel;
	protected float m_fVelTime = -1;
	protected ref array<R3D_GuidedMissileComponent> m_aRounds = {};
	protected float m_fCheckTimer;
	protected float m_fNoRoundTime;
	protected IEntity m_TraceOwner;
	protected RplComponent m_Rpl;
	protected ref TraceParam m_Trace = new TraceParam();

	//------------------------------------------------------------------------------------------------
	bool IsLasing()
	{
		return m_bActive;
	}

	//! The entity the spot is held on (a vehicle), null for a point of the world
	IEntity GetTargetEntity()
	{
		if (!m_bActive)
			return null;
		return m_Target;
	}

	//! World direction of the boresight line
	vector GetBoresight()
	{
		float el = m_fBoresightElevation * Math.DEG2RAD;
		return GetOwner().VectorToParent(Vector(0, Math.Sin(el), Math.Cos(el)));
	}

	vector GetOriginWorld()
	{
		return GetOwner().CoordToParent(m_vOrigin);
	}

	//! Where the boresight line meets the world now (the aiming mark); false beyond the range. For HUDs and the server.
	bool GetAimPoint(out vector point, out IEntity hitEntity = null)
	{
		vector from = GetOriginWorld();
		vector to = from + GetBoresight() * m_fMaxRange;
		float f = Trace(from, to, hitEntity);
		point = from + (to - from) * f;
		return f < 1;
	}

	//! The held spot, world space
	override bool GetGuidancePoint(out vector point, out vector velocity)
	{
		if (!m_bActive)
			return false;
		velocity = vector.Zero;
		if (m_TargetId.IsValid())
		{
			if (!m_Target)
				return false;
			point = m_Target.CoordToParent(m_vSpot);
			velocity = m_vTargetVel;
			return true;
		}
		point = m_vSpot;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsAuthority()
	{
		return !m_Rpl || !m_Rpl.IsProxy();
	}

	override void OnPostInit(IEntity owner)
	{
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		SetEventMask(owner, EntityEvent.FRAME);
		if (GetGame().InPlayMode() && IsAuthority())
			R3D_StoresFire.s_OnStoreLaunched.Insert(OnStoreLaunched);
	}

	override void OnDelete(IEntity owner)
	{
		R3D_StoresFire.s_OnStoreLaunched.Remove(OnStoreLaunched);
	}

	//! Server: a store left some aircraft; ours, with a laser seeker: designate (if not already) and hand it the source
	protected void OnStoreLaunched(IEntity vehicle, IEntity projectile, IEntity store)
	{
		if (vehicle != GetOwner() || !projectile)
			return;
		R3D_GuidedMissileComponent round = R3D_GuidedMissileComponent.Cast(projectile.FindComponent(R3D_GuidedMissileComponent));
		if (!round || round.m_eSeeker != R3D_ESeekerType.LASER)
			return;
		if (!m_bActive)
			Designate();
		round.SetSource(GetOwner());
	}

	override void OnRoundLaunched(R3D_GuidedMissileComponent round)
	{
		if (!m_aRounds.Contains(round))
			m_aRounds.Insert(round);
		m_fNoRoundTime = 0;
	}

	override void OnRoundGone(R3D_GuidedMissileComponent round)
	{
		m_aRounds.RemoveItem(round);
	}

	//! Server: take the point under the boresight as the spot; false (laser stays off) with nothing in range
	bool Designate()
	{
		if (!IsAuthority())
			return false;
		vector point;
		IEntity hit;
		if (!GetAimPoint(point, hit))
			return false;
		m_Target = null;
		m_TargetId = RplId.Invalid();
		m_vSpot = point;
		// a vehicle (or anything else replicated that can move): hold the spot on it
		IEntity root;
		if (hit)
			root = hit.GetRootParent();
		if (root && root.GetPhysics() && root.GetPhysics().IsDynamic())
		{
			RplComponent rpl = RplComponent.Cast(root.FindComponent(RplComponent));
			if (rpl && rpl.Id().IsValid())
			{
				m_Target = root;
				m_TargetId = rpl.Id();
				m_vSpot = root.CoordToLocal(point);
				m_vLastTargetPos = point;
				m_vTargetVel = vector.Zero;
				m_fVelTime = -1;
			}
		}
		m_bActive = true;
		m_fNoRoundTime = 0;
		m_fCheckTimer = 0;
		Replication.BumpMe();
		return true;
	}

	//! Server: laser off
	void Release()
	{
		if (!m_bActive)
			return;
		m_bActive = false;
		m_Target = null;
		m_TargetId = RplId.Invalid();
		Replication.BumpMe();
	}

	protected void OnTargetReplicated()
	{
		m_Target = null;
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(m_TargetId));
		if (rpl)
			m_Target = rpl.GetEntity();
		m_fVelTime = -1;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bActive || timeSlice <= 0)
			return;
		// the target's velocity, from the spot's own movement (works for proxies and for any entity)
		if (m_TargetId.IsValid())
		{
			if (!m_Target)
				OnTargetReplicated();
			if (m_Target)
			{
				vector p = m_Target.CoordToParent(m_vSpot);
				if (m_fVelTime >= 0)
					m_vTargetVel = vector.Lerp(m_vTargetVel, (p - m_vLastTargetPos) / timeSlice, Math.Min(timeSlice * 5, 1));
				m_vLastTargetPos = p;
				m_fVelTime = 0;
			}
		}
		if (!IsAuthority())
			return;

		// no round left: the laser stays on a moment, then goes off
		for (int i = m_aRounds.Count() - 1; i >= 0; i--)
		{
			if (!m_aRounds[i])
				m_aRounds.Remove(i);
		}
		if (m_aRounds.IsEmpty() && !HoldsWithoutRounds())
		{
			m_fNoRoundTime += timeSlice;
			if (m_fNoRoundTime > m_fHoldAfterRounds)
			{
				Release();
				return;
			}
		}
		m_fCheckTimer -= timeSlice;
		if (m_fCheckTimer > 0)
			return;
		m_fCheckTimer = m_fCheckInterval;
		if (!CanHold())
			Release();
	}

	//! Azimuth and elevation of a world point from the laser window, degrees from the nose line, and its range
	protected void Angles(vector point, out float az, out float el, out float range)
	{
		vector local = GetOwner().CoordToLocal(point) - m_vOrigin;
		range = local.Length();
		az = Math.Atan2(local[0], local[2]) * Math.RAD2DEG;
		el = 0;
		if (range > 0.01)
			el = Math.Asin(Math.Clamp(local[1] / range, -1, 1)) * Math.RAD2DEG;
	}

	//! The point is within m_fLimitWarning of a gimbal limit (the pilot's cue to ease off)
	bool NearLimit(vector point)
	{
		float az, el, range;
		Angles(point, az, el, range);
		float w = m_fLimitWarning;
		return Math.AbsFloat(az) > m_fAzimuthLimit - w || el > m_fElevationUp - w || el < -m_fElevationDown + w;
	}

	//! The spot is kept with no round in flight (a seeker that is locked before launch)
	protected bool HoldsWithoutRounds()
	{
		return false;
	}

	//! Server: the held spot is still inside the gimbal limits, in range and in sight of the laser window
	protected bool CanHold()
	{
		vector point, vel;
		if (!GetGuidancePoint(point, vel))
			return false;	// the target entity is gone
		IEntity owner = GetOwner();
		// a destroyed aircraft lases nothing (its wreck is still this entity)
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		if (damage && damage.IsDestroyed())
			return false;
		float az, el, range;
		Angles(point, az, el, range);
		if (range > m_fMaxRange * 1.1 || range < 1)
			return range < 1;
		if (Math.AbsFloat(az) > m_fAzimuthLimit || el > m_fElevationUp || el < -m_fElevationDown)
			return false;
		// in sight: nothing between the window and a point just short of the spot (the spot's own surface, and the
		// target itself, do not count)
		vector from = GetOriginWorld();
		vector to = from + (point - from) * Math.Max(1 - 2 / range, 0);
		IEntity hit;
		float f = Trace(from, to, hit);
		if (f >= 1)
			return true;
		return hit && m_Target && hit.GetRootParent() == m_Target;
	}

	//------------------------------------------------------------------------------------------------
	//! Fraction of from-to before something other than this aircraft is met (1: nothing); terrain, objects, water
	protected float Trace(vector from, vector to, out IEntity hitEntity)
	{
		TraceParam tp = m_Trace;
		tp.TraceEnt = null;
		tp.Start = from;
		tp.End = to;
		tp.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		tp.LayerMask = EPhysicsLayerPresets.Projectile;
		m_TraceOwner = GetOwner();
		float f = GetOwner().GetWorld().TraceMove(tp, NotOwnAircraft);
		hitEntity = tp.TraceEnt;
		return f;
	}

	protected bool NotOwnAircraft(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		return e.GetRootParent() != m_TraceOwner;
	}
}
