//! What an attack run knows: its settings, its progress and its stores. One attack is one action, R3D_AirAction_Attack, built up in
//! layers, a file each: state, targets and safety, release, and the action itself, which plans and flies the runs
[BaseContainerProps(insertable: false)]
class R3D_AirAttackState : R3D_AirAction
{
	[Attribute("0", UIWidgets.EditBox, "Speed in the dive, km/h (0: the mission's speed)")]
	float m_fSpeedKmh;

	protected R3D_EAirAttackPhase m_ePhase;
	protected int m_iShots;	//!< passes the trigger was used on (test / log)
	protected bool m_bFiredThisPass;
	protected bool m_bRadio;
	protected bool m_bFlownOver;
	protected vector m_vSmoke;
	protected float m_fSmokeRadius;

	//! Verified friendly smoke remains protected even on a danger-close order.
	void SetRadioSmoke(vector point, float radius)
	{
		m_vSmoke = point;
		m_fSmokeRadius = radius;
	}

	bool IsFlyingOver()
	{
		return m_bRadio && m_ePhase == R3D_EAirAttackPhase.FLYOVER;
	}

	bool HasFlownOver()
	{
		return m_bRadio && m_bFlownOver;
	}

	bool IsRadio()
	{
		return m_bRadio;
	}

	//! A missile, a gun burst and any subsequent bursts on one pass count only once.
	protected void RecordFiredPass()
	{
		if (m_bFiredThisPass)
			return;
		m_bFiredThisPass = true;
		m_iShots++;
	}

	int GetFiredPasses()
	{
		return m_iShots;
	}

	//------------------------------------------------------------------------------------------------
	protected float Speed(R3D_AirMissionRun run)
	{
		if (m_fSpeedKmh > 0)
			return m_fSpeedKmh;
		return run.m_fSpeedKmh;
	}

	protected static vector GroundAim(BaseWorld world, vector p)
	{
		vector a = p;
		float ground = world.GetSurfaceY(p[0], p[2]);
		if (a[1] < ground || a[1] > ground + 30)
			a[1] = ground;	// a waypoint's altitude is not the target's: on the ground under it
		a[1] = a[1] + 1;
		return a;
	}

	protected static bool IsDestroyed(IEntity e)
	{
		SCR_DamageManagerComponent dm = SCR_DamageManagerComponent.Cast(e.FindComponent(SCR_DamageManagerComponent));
		return dm && dm.GetState() == EDamageState.DESTROYED;
	}

	//! See R3D_AirAction_Attack
	protected void SelectPrimary(R3D_AirMissionRun run)
	{
	}

	//! See R3D_AirAttackRelease
	protected bool MissilesAvailable(R3D_AirMissionRun run)
	{
		return false;
	}

	//! See R3D_AirAttackRelease
	protected bool MissileTarget(R3D_AirMissionRun run)
	{
		return false;
	}
}
