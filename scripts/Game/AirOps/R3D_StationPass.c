//! Arma Reforger Game Master. A single use of the profile's usual action. The station must have a live
//! match inside its boundary throughout. Never substitute a point or another entity for the selected one.
class R3D_StationPass : R3D_AirAction_Attack
{
	protected R3D_FlightTask m_Area;
	protected Faction m_Side;
	protected array<IEntity> m_Visited;
	protected IEntity m_Found;
	protected float m_fNearest;

	protected bool Eligible(IEntity entity)
	{
		if (!entity || (!Vehicle.Cast(entity) && !ChimeraCharacter.Cast(entity)))
			return false;
		vector p = entity.GetOrigin();
		if (m_Area.Outside(p) > 0)
			return false;
		float ground = Math.Max(entity.GetWorld().GetSurfaceY(p[0], p[2]), 0);
		if (p[1] > ground + 30)
			return false;
		return RadioCandidate(entity, m_Side, R3D_EAirAttackTarget.ENEMY_ANY);
	}

	protected bool Consider(IEntity entity)
	{
		float distance = vector.DistanceXZ(entity.GetOrigin(), m_Area.m_vPosition);
		if (distance < m_fNearest && !m_Visited.Contains(entity) && Eligible(entity))
		{
			m_fNearest = distance;
			m_Found = entity;
		}
		return true;
	}

	bool Find(R3D_AirMissionRun run, R3D_FlightTask area, array<IEntity> visited)
	{
		if (!GetGame().GetFactionManager())
			return false;
		m_Side = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide());
		if (!m_Side)
			return false;
		m_Area = area;
		m_Visited = visited;
		m_fNearest = float.MAX;
		float half = area.m_fAreaSize * 0.5;
		if (area.m_eTask == R3D_EFlightTask.ORBIT)
			half = area.m_fRadius;
		BaseWorld world = run.GetAircraft().GetWorld();
		vector low, high;
		GetGame().GetWorldEntity().GetWorldBounds(low, high);
		vector p = area.m_vPosition;
		world.QueryEntitiesByAABB(Vector(p[0] - half, low[1], p[2] - half), Vector(p[0] + half, high[1], p[2] + half), Consider, null, EQueryEntitiesFlags.DYNAMIC);
		if (!m_Found)
			return false;
		visited.Insert(m_Found);
		return true;
	}

	bool StillEligible()
	{
		return m_Area.m_bEngage && Eligible(m_Found);
	}

	override protected IEntity Acquire(R3D_AirMissionRun run, vector center)
	{
		return m_Found;
	}

	//! A script-created action has no attribute defaults. Copy configuration only, never the state
	//! of another pass. The station supplies the entity and allows one pass per match.
	void Configure(notnull R3D_AirAction_Attack source)
	{
		m_iPasses = 1;
		m_eTarget = R3D_EAirAttackTarget.ENEMY_ANY;
		m_fHeading = source.m_fHeading;
		m_fSpeedKmh = source.m_fSpeedKmh;
		m_fRollInDistance = source.m_fRollInDistance;
		m_fRollInHeight = source.m_fRollInHeight;
		m_fFloor = source.m_fFloor;
		m_fTimeout = source.m_fTimeout;
		m_iWeaponGroup = source.m_iWeaponGroup;
		m_eWeapon = source.m_eWeapon;
		m_sStorePrefab = source.m_sStorePrefab;
		m_fAimTolerance = source.m_fAimTolerance;
		m_fFireRadius = source.m_fFireRadius;
		m_fFireMin = source.m_fFireMin;
		m_fFireMax = source.m_fFireMax;
		m_fMinBurst = source.m_fMinBurst;
		m_fSpread = source.m_fSpread;
		m_fFriendlyGuard = source.m_fFriendlyGuard;
		m_fGunFireRadius = source.m_fGunFireRadius;
		m_fGunSpeed = source.m_fGunSpeed;
		m_fGunDrag = source.m_fGunDrag;
		m_sMissileGroup = source.m_sMissileGroup;
		m_iMissiles = source.m_iMissiles;
		m_fMissileMax = source.m_fMissileMax;
		m_fMissileMin = source.m_fMissileMin;
		SetTargetPosition(m_Found.GetOrigin());
	}
}
