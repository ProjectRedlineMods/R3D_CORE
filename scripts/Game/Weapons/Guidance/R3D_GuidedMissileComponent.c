enum R3D_ESeekerType
{
	LASER,		//!< semi-active laser: homes on the spot of the launching aircraft's R3D_LaserDesignatorComponent
	TV,			//!< electro-optical, lock before launch: the aircraft's R3D_TVSeekerComponent hands its lock to the round, which then homes on its own (fire and forget)
}

//------------------------------------------------------------------------------------------------
//! Steers a round that flies on the game's own MissileMoveComponent (thrust, drag, fuze, warhead and hit detection stay
//! vanilla) onto the point its guidance source gives: proportional navigation on the line of sight, as a sideways
//! force each frame. Without a point, or with it outside the seeker's view, the round flies on unguided.
//! The server sets the source at launch (R3D_LaserDesignatorComponent does, from R3D_StoresFire's launch invoker); it
//! is replicated by RplId, and every machine steers its own copy of the round from the same replicated point, so
//! what players see follows the server's round, whose warhead is the one that counts.
class R3D_GuidedMissileComponentClass : ScriptGameComponentClass
{
}

class R3D_GuidedMissileComponent : ScriptGameComponent
{
	//! EOnFrame on every machine: a plain ScriptComponent is not ticked on remote proxies (see R3D_AircraftFrameComponent)
	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}

	[Attribute("0", UIWidgets.ComboBox, "Seeker", enums: ParamEnumArray.FromEnum(R3D_ESeekerType))]
	R3D_ESeekerType m_eSeeker;

	[Attribute("30", UIWidgets.EditBox, "Seeker view: half angle about the round's axis, degrees")]
	float m_fSeekerHalfAngle;

	[Attribute("3.5", UIWidgets.EditBox, "Navigation constant (3-5)")]
	float m_fNavConstant;

	[Attribute("12", UIWidgets.EditBox, "Most sideways acceleration, g")]
	float m_fMaxG;

	[Attribute("0.5", UIWidgets.EditBox, "Flight time before guidance starts, s (clear of the aircraft)")]
	float m_fDelay;

	[Attribute("1", UIWidgets.CheckBox, "Hold the round up against gravity while it guides")]
	bool m_bGravityCompensation;

	[Attribute("0.2", UIWidgets.EditBox, "Interval of the seeker's check that it sees the point, s (0: no check)")]
	float m_fSightInterval;

	[Attribute("80", UIWidgets.EditBox, "Speed below which the fins have no authority, m/s")]
	float m_fNoAuthoritySpeed;

	[Attribute("220", UIWidgets.EditBox, "Speed from which the fins have full authority, m/s")]
	float m_fFullAuthoritySpeed;

	[RplProp(onRplName: "OnSourceReplicated")]
	protected RplId m_SourceId = RplId.Invalid();

	//! A target of the round's own (fire and forget): an entity and the point on it (its space), or a world point
	[RplProp(onRplName: "OnSourceReplicated")]
	protected bool m_bOwnTarget;
	[RplProp()]
	protected RplId m_OwnTargetId = RplId.Invalid();
	[RplProp(onRplName: "OnSourceReplicated")]
	protected vector m_vOwnSpot;
	protected IEntity m_OwnTarget;
	protected vector m_vOwnLast, m_vOwnVel;
	protected bool m_bOwnSeen;
	protected bool m_bOwnHandoff;	// m_vOwnLast holds the target's world point from the handoff (fallback if it vanishes before the first frame)

	protected R3D_GuidanceSourceComponent m_Source;
	protected MissileMoveComponent m_Move;
	protected float m_fMass = -1;
	protected float m_fAge;
	protected bool m_bLaunched;
	protected bool m_bGuiding;
	protected float m_fLastRange = -1;
	protected float m_fSightTimer;
	protected bool m_bInSight = true;
	protected bool m_bTicking;
	protected ref TraceParam m_Trace = new TraceParam();

	//------------------------------------------------------------------------------------------------
	//! Server: the entity whose R3D_GuidanceSourceComponent this round homes on
	void SetSource(IEntity sourceEntity)
	{
		if (!Replication.IsServer())
			return;
		m_Source = R3D_GuidanceSourceComponent.Of(sourceEntity);
		m_SourceId = RplId.Invalid();
		if (m_Source)
		{
			RplComponent rpl = RplComponent.Cast(sourceEntity.FindComponent(RplComponent));
			if (rpl)
				m_SourceId = rpl.Id();
			m_Source.OnRoundLaunched(this);
		}
		StartGuidance();
		Replication.BumpMe();
	}

	//! Server: the round's own target from now on: a point on an entity (entity space), or with no entity a world point
	void SetOwnTarget(IEntity target, vector spot)
	{
		if (!Replication.IsServer())
			return;
		m_bOwnTarget = true;
		m_OwnTarget = target;
		m_OwnTargetId = RplId.Invalid();
		m_vOwnSpot = spot;
		if (target)
		{
			RplComponent rpl = RplComponent.Cast(target.FindComponent(RplComponent));
			if (rpl)
				m_OwnTargetId = rpl.Id();
			m_vOwnLast = target.CoordToParent(spot);
			m_bOwnHandoff = true;
		}
		StartGuidance();
		Replication.BumpMe();
	}

	bool HasOwnTarget()
	{
		return m_bOwnTarget;
	}

	//! The round's own target point now; a target that is gone leaves its last point
	protected bool OwnPoint(float timeSlice, out vector point, out vector velocity)
	{
		if (m_OwnTargetId.IsValid())
		{
			if (!m_OwnTarget)
			{
				RplComponent rpl = RplComponent.Cast(Replication.FindItem(m_OwnTargetId));
				if (rpl)
					m_OwnTarget = rpl.GetEntity();
			}
			if (m_OwnTarget)
			{
				point = m_OwnTarget.CoordToParent(m_vOwnSpot);
				if (m_bOwnSeen)
					m_vOwnVel = vector.Lerp(m_vOwnVel, (point - m_vOwnLast) / timeSlice, Math.Min(timeSlice * 5, 1));
				m_vOwnLast = point;
				m_bOwnSeen = true;
				velocity = m_vOwnVel;
				return true;
			}
			if (!m_bOwnSeen && !m_bOwnHandoff)
				return false;
			point = m_vOwnLast;
			velocity = vector.Zero;
			return true;
		}
		point = m_vOwnSpot;
		velocity = vector.Zero;
		return true;
	}

	R3D_GuidanceSourceComponent GetSource()
	{
		return m_Source;
	}

	//! Homing on a point this frame (for tests and HUDs)
	bool IsGuiding()
	{
		return m_bGuiding;
	}

	//! Range to the point when last guided, m (-1: never)
	float GetLastRange()
	{
		return m_fLastRange;
	}

	//! Frame updates start with the source (a round waiting in its launcher, or fired unguided, is never ticked)
	protected void StartGuidance()
	{
		if (m_bTicking || !m_Move || (!m_SourceId.IsValid() && !m_bOwnTarget))
			return;
		m_bTicking = true;
		SetEventMask(GetOwner(), EntityEvent.FRAME);
		GetOwner().SetFlags(EntityFlags.ACTIVE, false);
	}

	protected void OnSourceReplicated()
	{
		StartGuidance();
		if (m_bOwnTarget && !m_bOwnHandoff && m_OwnTargetId.IsValid())
		{
			// proxy: remember where the target was when the handoff arrived, in case it is gone before the first frame
			RplComponent target = RplComponent.Cast(Replication.FindItem(m_OwnTargetId));
			if (target && target.GetEntity())
			{
				m_vOwnLast = target.GetEntity().CoordToParent(m_vOwnSpot);
				m_bOwnHandoff = true;
			}
		}
		m_Source = null;
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(m_SourceId));
		if (rpl)
			m_Source = R3D_GuidanceSourceComponent.Of(rpl.GetEntity());
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		m_Move = MissileMoveComponent.Cast(owner.FindComponent(MissileMoveComponent));
		if (!m_Move)
			return;
		BaseContainer source = m_Move.GetComponentSource(owner);
		if (source)
			source.Get("Mass", m_fMass);
		if (m_fMass <= 0)
			m_fMass = 1;
		StartGuidance();	// a round streamed in with its source already set
	}

	override void OnDelete(IEntity owner)
	{
		if (m_Source)
			m_Source.OnRoundGone(this);
	}

	//! Nothing between the round and a point just short of the spot (the surface the spot lies on does not count)
	protected bool SeesPoint(IEntity owner, vector point, float range)
	{
		if (range < 6)
			return true;
		vector from = owner.GetOrigin();
		TraceParam tp = m_Trace;
		tp.TraceEnt = null;
		tp.Start = from;
		tp.End = from + (point - from) * (1 - 4 / range);
		tp.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		tp.LayerMask = EPhysicsLayerPresets.Projectile;
		tp.Exclude = owner;
		return owner.GetWorld().TraceMove(tp, null) >= 1;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_bGuiding = false;
		if (!m_Move || timeSlice <= 0)
			return;
		vector v = m_Move.GetVelocity();
		float speed = v.Length();
		if (!m_bLaunched)
		{
			if (speed < 1)
				return;
			m_bLaunched = true;
		}
		m_fAge += timeSlice;
		if (m_fAge < m_fDelay || speed < 1)
			return;
		vector point, pointVel;
		if (m_bOwnTarget)
		{
			if (!OwnPoint(timeSlice, point, pointVel))
				return;
		}
		else
		{
			if (!m_Source && m_SourceId.IsValid())
				OnSourceReplicated();	// the source streamed in after the round
			if (!m_Source || !m_Source.GetGuidancePoint(point, pointVel))
				return;
		}
		vector r = point - owner.GetOrigin();
		float range = r.Length();
		if (range < 0.5)
			return;
		vector los = r / range;
		// seeker view, about the round's axis
		if (vector.Dot(owner.GetTransformAxis(2), los) < Math.Cos(m_fSeekerHalfAngle * Math.DEG2RAD))
			return;

		// the seeker must see the point itself (a ridge can hide it from the round while the aircraft still sees it)
		if (m_fSightInterval > 0)
		{
			m_fSightTimer -= timeSlice;
			if (m_fSightTimer <= 0)
			{
				m_fSightTimer = m_fSightInterval;
				m_bInSight = SeesPoint(owner, point, range);
			}
			if (!m_bInSight)
				return;
		}

		// proportional navigation: a = N * Vc * (omega x los), omega = (r x vRel) / r2 the line of sight's turn rate
		vector vRel = pointVel - v;
		float closing = -vector.Dot(vRel, los);
		vector omega = (r * vRel) * (1 / (range * range));
		vector accel = (omega * los) * (m_fNavConstant * Math.Max(closing, 0));
		if (m_bGravityCompensation)
		{
			// against gravity, across the flight path only (no free thrust along it)
			vector dir = v / speed;
			vector up = vector.Up * 9.81;
			accel += up - dir * vector.Dot(up, dir);
		}
		float authority = Math.Clamp((speed - m_fNoAuthoritySpeed) / Math.Max(m_fFullAuthoritySpeed - m_fNoAuthoritySpeed, 1), 0, 1);
		float limit = m_fMaxG * 9.81 * authority;
		float want = accel.Length();
		if (want > limit && want > 0)
			accel *= limit / want;
		if (limit <= 0)
			return;
		m_Move.AddForce(accel * m_fMass);
		m_bGuiding = true;
		m_fLastRange = range;
	}
}
