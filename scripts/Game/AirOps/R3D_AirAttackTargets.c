//! Finding what to aim at, and keeping clear of friendly units
[BaseContainerProps(insertable: false)]
class R3D_AirAttackTargets : R3D_AirAttackState
{
	[Attribute("0", UIWidgets.ComboBox, "What is attacked", "", ParamEnumArray.FromEnum(R3D_EAirAttackTarget))]
	R3D_EAirAttackTarget m_eTarget;

	[Attribute("400", UIWidgets.EditBox, "Search radius around the target point for a target, metres")]
	float m_fSearchRadius;
	protected int m_iMissilesFired;
	protected int m_iMissilesBefore;	// m_iMissilesFired when this pass began
	protected bool m_bMissilePass;
	protected int m_iMissileStep;		// 0 waiting for the lock, 1 group selected, 2 trigger pressed, 3 done
	protected float m_fMissileAt;
	protected IEntity m_Target;
	protected vector m_vAim;
	protected float m_fRadioHalfWidth;
	protected float m_fNextSearch;

	//------------------------------------------------------------------------------------------------
	protected static Faction s_Own;
	protected static R3D_EAirAttackTarget s_eSearch;
	protected static vector s_vFrom;
	protected static IEntity s_Best;
	protected static float s_fBest;
	protected static bool s_bFriendly;

	protected IEntity FindTarget(R3D_AirMissionRun run, vector p, bool vehiclesOnly = false)
	{
		s_Own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide());
		if (!s_Own)
			return null;
		s_eSearch = m_eTarget;
		if (vehiclesOnly)
			s_eSearch = R3D_EAirAttackTarget.ENEMY_VEHICLE;
		s_vFrom = p;
		s_Best = null;
		s_fBest = 1e9;
		run.GetAircraft().GetWorld().QueryEntitiesBySphere(p, m_fSearchRadius, AddTarget, null, EQueryEntitiesFlags.DYNAMIC);
		return s_Best;
	}

	//! A six-digit cell is half-open on its northern and eastern edges. Bounds queries also return
	//! objects protruding from adjacent cells, so test the actual aim point before choosing one.
	protected bool InSquare(vector p, vector center)
	{
		vector d = p - center;
		return d[0] >= -m_fRadioHalfWidth && d[0] < m_fRadioHalfWidth && d[2] >= -m_fRadioHalfWidth && d[2] < m_fRadioHalfWidth;
	}

	protected vector TargetPoint(IEntity e)
	{
		if (m_eTarget != R3D_EAirAttackTarget.ENEMY_BUILDING)
			return e.GetOrigin();
		vector low, high;
		e.GetWorldBounds(low, high);
		return (low + high) * 0.5;
	}

	protected bool ProtectedBySmoke(vector p, float margin = 0)
	{
		return m_bRadio && m_fSmokeRadius > 0 && vector.DistanceXZ(p, m_vSmoke) <= m_fSmokeRadius + margin;
	}

	//! Map buildings usually have no faction. Require a real standing building and reject allied ownership or occupants.
	protected static bool BuildingEligible(IEntity e, Faction own)
	{
		if (!Building.Cast(e) || IsDestroyed(e))
			return false;
		BuildingClass data = BuildingClass.Cast(e.GetPrefabData());
		if (!data || !data.IsBuilding())
			return false;
#ifdef ENABLE_BUILDING_DESTRUCTION
		SCR_DestructibleBuildingEntity destructible = SCR_DestructibleBuildingEntity.Cast(e);
		if (destructible && destructible.GetDestroyed())
			return false;
#endif
		string name = e.GetPrefabData().GetPrefabName();
		name.ToLower();
		if (name.Contains("ruin") || name.Contains("rubble") || name.Contains("destroyed"))
			return false;
		Faction owner = EntityFaction(e);
		if (owner && !own.IsFactionEnemy(owner))
			return false;
		vector low, high;
		e.GetWorldBounds(low, high);
		s_Own = own;
		s_bFriendly = false;
		e.GetWorld().QueryEntitiesByAABB(low, high, AddRadioFriendly, null, EQueryEntitiesFlags.DYNAMIC);
		return !s_bFriendly;
	}

	protected bool RadioCandidate(IEntity e, Faction own, R3D_EAirAttackTarget kind)
	{
		if (kind == R3D_EAirAttackTarget.ENEMY_BUILDING)
			return BuildingEligible(e, own);
		if (!MatchesTarget(e, own, kind))
			return false;
		// An enemy vehicle can be captured before its affiliation updates.
		if (Vehicle.Cast(e))
		{
			s_Own = own;
			return AddRadioFriendly(e);
		}
		return true;
	}

	protected ref array<IEntity> m_aRadioCandidates = {};

	protected bool AddRadioCandidate(IEntity entity)
	{
		m_aRadioCandidates.Insert(entity);
		return true;
	}

	protected IEntity SearchSquare(R3D_AirMissionRun run, vector center, R3D_EAirAttackTarget kind)
	{
		Faction own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide());
		if (!own)
			return null;
		vector extent = Vector(m_fRadioHalfWidth, 200, m_fRadioHalfWidth);
		EQueryEntitiesFlags flags = EQueryEntitiesFlags.DYNAMIC;
		if (kind == R3D_EAirAttackTarget.ENEMY_BUILDING)
			flags = EQueryEntitiesFlags.ALL;
		// Collect first so checking building occupancy never nests two world queries.
		m_aRadioCandidates.Clear();
		run.GetAircraft().GetWorld().QueryEntitiesByAABB(center - extent, center + extent, AddRadioCandidate, null, flags);
		IEntity best;
		float bestDistance = 1e9;
		foreach (IEntity candidate : m_aRadioCandidates)
		{
			if (!candidate || (kind == R3D_EAirAttackTarget.ENEMY_BUILDING && !Building.Cast(candidate)))
				continue;
			vector p = TargetPoint(candidate);
			float distance = vector.DistanceXZ(center, p);
			if (distance >= bestDistance || !InSquare(p, center) || ProtectedBySmoke(p))
				continue;
			if (RadioCandidate(candidate, own, kind))
			{
				bestDistance = distance;
				best = candidate;
			}
		}
		m_aRadioCandidates.Clear();
		return best;
	}

	protected IEntity Acquire(R3D_AirMissionRun run, vector center)
	{
		if (m_eTarget == R3D_EAirAttackTarget.POINT)
			return null;
		bool preferVehicles = m_eTarget == R3D_EAirAttackTarget.ENEMY_ANY && MissilesAvailable(run);
		IEntity target;
		if (m_fRadioHalfWidth > 0)
		{
			if (preferVehicles)
				target = SearchSquare(run, center, R3D_EAirAttackTarget.ENEMY_VEHICLE);
			if (!target)
				target = SearchSquare(run, center, m_eTarget);
		}
		else
		{
			if (preferVehicles)
				target = FindTarget(run, center, true);
			if (!target)
				target = FindTarget(run, center);
		}
		return target;
	}

	protected void SearchOnApproach(R3D_AirMissionRun run)
	{
		if (m_fRadioHalfWidth <= 0 || m_eTarget == R3D_EAirAttackTarget.POINT || run.Now() < m_fNextSearch)
			return;
		m_fNextSearch = run.Now() + 1;
		if (RadioTargetValid(run))
			return;
		m_Target = Acquire(run, run.GetMission().GetOrigin());
		// Mid-pass, the choice of weapon belonged to the target before.
		if (m_ePhase == R3D_EAirAttackPhase.AIM)
		{
			m_bMissilePass = MissileTarget(run);
			m_fMissileAt = 0;
			if (m_iMissilesFired == m_iMissilesBefore)
				m_iMissileStep = 0;	// the attempt on the target before ended without a launch
		}
		if (m_Target)
			run.Log("CAS: target located on approach");
	}

	protected bool TrackingVehicle(R3D_AirMissionRun run)
	{
		return m_bRadio && m_fRadioHalfWidth > 0 && m_Target && Vehicle.Cast(m_Target) && RadioTargetValid(run);
	}

	protected bool RadioTargetValid(R3D_AirMissionRun run)
	{
		if (!m_bRadio)
		{
			// a target that has come over to the aircraft's side on the way (a captured vehicle) is let go
			if (!m_Target)
				return true;
			Faction side = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide());
			Faction its = EntityFaction(m_Target);
			if (side && its && (its == side || side.IsFactionFriendly(its)))
				return false;
			// its own side sits in it already
			s_Own = side;
			return !side || !Vehicle.Cast(m_Target) || AddRadioFriendly(m_Target);
		}
		if (m_eTarget == R3D_EAirAttackTarget.POINT)
			return !ProtectedBySmoke(m_vAim);
		if (!m_Target)
			return false;
		vector p = TargetPoint(m_Target);
		vector center = run.GetMission().GetOrigin();
		if (ProtectedBySmoke(p))
			return false;
		// Only a vehicle previously acquired in this square may be followed outside it.
		if (m_fRadioHalfWidth <= 0 || !InSquare(p, center))
		{
			if ((m_fRadioHalfWidth > 0 && !Vehicle.Cast(m_Target)) || vector.DistanceXZ(p, center) > m_fSearchRadius)
				return false;
		}
		Faction own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide());
		return own && RadioCandidate(m_Target, own, m_eTarget);
	}

	protected static bool MatchesTarget(IEntity e, Faction own, R3D_EAirAttackTarget kind)
	{
		if (kind == R3D_EAirAttackTarget.ENEMY_BUILDING)
			return false;
		if (Vehicle.Cast(e))
		{
			if (kind == R3D_EAirAttackTarget.ENEMY_INFANTRY)
				return false;
		}
		else
		{
			ChimeraCharacter ch = ChimeraCharacter.Cast(e);
			if (kind == R3D_EAirAttackTarget.ENEMY_VEHICLE || !ch || ch.IsInVehicle())
				return false;
		}
		Faction f = EntityFaction(e);
		return f && own.IsFactionEnemy(f) && !IsDestroyed(e);
	}

	protected static bool AddTarget(IEntity e)
	{
		if (!MatchesTarget(e, s_Own, s_eSearch))
			return true;
		if (Vehicle.Cast(e) && !AddRadioFriendly(e))
			return true;	// the aircraft's own side sits in it
		float d = vector.DistanceXZ(e.GetOrigin(), s_vFrom);
		if (d < s_fBest)
		{
			s_fBest = d;
			s_Best = e;
		}
		return true;
	}

	protected bool FriendlyNear(R3D_AirMissionRun run, vector p, float r)
	{
		s_Own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide());
		if (m_bRadio)
			return RadioFriendliesNear(s_Own, p, r);
		if (!s_Own)
			return false;
		s_bFriendly = false;
		run.GetAircraft().GetWorld().QueryEntitiesBySphere(p, r, AddFriendly, null, EQueryEntitiesFlags.DYNAMIC);
		return s_bFriendly;
	}

	//! Shared by the radio request check and the final in-flight guard.
	static bool RadioFriendliesNear(Faction own, vector p, float radius)
	{
		if (!own || radius <= 0)
			return false;
		s_Own = own;
		s_bFriendly = false;
		GetGame().GetWorld().QueryEntitiesBySphere(p, radius, AddRadioFriendly, null, EQueryEntitiesFlags.DYNAMIC);
		return s_bFriendly;
	}

	protected static bool AddRadioFriendly(IEntity e)
	{
		if (!AddFriendly(e))
			return false;
		if (!Vehicle.Cast(e))
			return true;
		BaseCompartmentManagerComponent cm = BaseCompartmentManagerComponent.Cast(e.FindComponent(BaseCompartmentManagerComponent));
		if (!cm)
			return true;
		array<BaseCompartmentSlot> seats = {};
		cm.GetCompartments(seats);
		foreach (BaseCompartmentSlot seat : seats)
		{
			if (seat && seat.GetOccupant() && !AddFriendly(seat.GetOccupant()))
				return false;
		}
		return true;
	}

	protected static bool AddFriendly(IEntity e)
	{
		if (!ChimeraCharacter.Cast(e) || IsDestroyed(e))
			return true;
		Faction f = EntityFaction(e);
		if (f && (f == s_Own || s_Own.IsFactionFriendly(f)))
		{
			s_bFriendly = true;
			return false;
		}
		return true;
	}

	protected static Faction EntityFaction(IEntity e)
	{
		FactionAffiliationComponent fa = FactionAffiliationComponent.Cast(e.FindComponent(FactionAffiliationComponent));
		if (!fa)
			return null;
		return fa.GetAffiliatedFaction();
	}
}
