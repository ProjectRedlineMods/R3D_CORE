// Arma Reforger (Enfusion) - R3D air missions: the Attack action.
// Passes on a ground point or a target found near it, flown with the autopilot's AIM mode; the selected
// weapon group's trigger is held through ADM_AirplaneInput.SetAutopilotFire. Server only.

enum R3D_EAirAttackTarget
{
	POINT,			//!< the waypoint's ground point
	ENEMY_VEHICLE,	//!< the nearest enemy vehicle within the search radius (else the point)
	ENEMY_ANY,		//!< the nearest enemy vehicle or character within the search radius (else the point)
	ENEMY_INFANTRY,	//!< the nearest dismounted enemy character
	ENEMY_BUILDING	//!< an intact structure in the requested square
}

enum R3D_EAirAttackWeapon
{
	TRIGGER_HELD,	//!< guns: the trigger is held while aimed inside the firing window
	SINGLE_PRESS	//!< stores (bombs, rocket pods): one press per pass at the release range
}

enum R3D_EAirAttackPhase
{
	SETUP,
	INBOUND,	//!< to the roll-in point
	AIM,		//!< on the line to the target
	OUTBOUND,	//!< after the pull-out, around for the next pass
	FLYOVER		//!< unarmed look at the radio grid before the first pass
}

[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Attack : R3D_AirAction
{
	[Attribute("0", UIWidgets.ComboBox, "What is attacked", "", ParamEnumArray.FromEnum(R3D_EAirAttackTarget))]
	R3D_EAirAttackTarget m_eTarget;

	[Attribute("-1", UIWidgets.EditBox, "Target point: -1 this waypoint, -2 the mission entity's position, n: waypoint n")]
	int m_iTargetPoint;

	[Attribute("400", UIWidgets.EditBox, "Search radius around the target point for a target, metres")]
	float m_fSearchRadius;

	[Attribute("0", UIWidgets.EditBox, "Weapon group index on the aircraft's weapons rack (as listed on the rack)")]
	int m_iWeaponGroup;

	[Attribute("0", UIWidgets.ComboBox, "How the weapon group is fired", "", ParamEnumArray.FromEnum(R3D_EAirAttackWeapon))]
	R3D_EAirAttackWeapon m_eWeapon;

	[Attribute("1", UIWidgets.EditBox, "Passes")]
	int m_iPasses;

	[Attribute("-1", UIWidgets.EditBox, "Attack heading, degrees (-1: from the previous waypoint)")]
	float m_fHeading;

	[Attribute("4000", UIWidgets.EditBox, "Roll-in: distance from the target the dive starts, metres")]
	float m_fRollInDistance;

	[Attribute("1600", UIWidgets.EditBox, "Roll-in: height above the target, metres (keep the line under the autopilot's 30 deg dive)")]
	float m_fRollInHeight;

	[Attribute("200", UIWidgets.EditBox, "Pull-out floor above the ground, metres")]
	float m_fFloor;

	[Attribute("0", UIWidgets.EditBox, "Speed in the dive, km/h (0: the mission's speed)")]
	float m_fSpeedKmh;

	[Attribute("4", UIWidgets.EditBox, "Aimed when the flight path is within this many degrees of the target")]
	float m_fAimTolerance;

	[Attribute("100", UIWidgets.EditBox, "Trigger held: fire while the nose line meets the ground within this many metres of the aim point")]
	float m_fFireRadius;

	[Attribute("2400", UIWidgets.EditBox, "Firing window: farthest slant range, metres (single press: the release range)")]
	float m_fFireMax;

	[Attribute("600", UIWidgets.EditBox, "Firing window: nearest slant range, metres (trigger held)")]
	float m_fFireMin;

	[Attribute("2.5", UIWidgets.EditBox, "Trigger held: once firing starts, keep the burst going at least this many seconds (suppression)")]
	float m_fMinBurst;

	[Attribute("25", UIWidgets.EditBox, "Spread: each pass aims at a random spot this far from the target, metres (an assist, not a guaranteed hit)")]
	float m_fSpread;

	[Attribute("150", UIWidgets.EditBox, "Hold fire when a friendly is this close to the target, metres (0: no check)")]
	float m_fFriendlyGuard;

	[Attribute("420", UIWidgets.EditBox, "Give up after this many seconds per pass")]
	float m_fTimeout;

	[Attribute("", UIWidgets.EditBox, "Vehicles: weapon group (name contains this) fired once a pass with the aircraft's TV seeker locked on the vehicle; empty: the gun only")]
	string m_sMissileGroup;

	[Attribute("2", UIWidgets.EditBox, "Most missiles fired in this attack")]
	int m_iMissiles;

	[Attribute("5000", UIWidgets.EditBox, "Missiles: lock and fire from this slant range in, metres")]
	float m_fMissileMax;

	[Attribute("1500", UIWidgets.EditBox, "Missiles: not closer than this, metres")]
	float m_fMissileMin;

	[Attribute("0", UIWidgets.EditBox, "Trigger held: the gun's muzzle speed, m/s (its shell's InitSpeed), for where the rounds come down (0: aim along the nose line)")]
	float m_fGunSpeed;

	[Attribute("0", UIWidgets.EditBox, "Trigger held: the gun shell's AirDrag (deceleration per speed squared)")]
	float m_fGunDrag;

	[Attribute("40", UIWidgets.EditBox, "Trigger held: fire while the rounds' predicted impact is within this many metres of the aim point (at most the fire radius)")]
	float m_fGunFireRadius;

	protected ref R3D_GunImpactTracker m_Impacts;
	protected bool m_bGunAimed;		// the miss is the predicted impact's (else the nose line's)
	protected vector m_vPassCorr;	// aim point shift from the earlier passes' misses (horizontal)
	protected vector m_vGunOffset;	// where the rounds come down less where the flight path meets the ground (horizontal)
	protected vector m_vMissDbg;	// (log) the predicted impact's offset from the aim point, world x/z

	protected R3D_EAirAttackPhase m_ePhase;
	protected int m_iReturnRouteLastIndex;
	protected int m_iMissilesFired;
	protected int m_iMissilesBefore;	// m_iMissilesFired when this pass began
	protected int m_iMissileGroup = -2;	// -2 not looked up yet, -1 none
	protected bool m_bMissilePass;
	protected int m_iMissileStep;		// 0 waiting for the lock, 1 group selected, 2 trigger pressed, 3 done
	protected float m_fMissileAt;
	protected int m_iPass;
	protected float m_fGiveUp;
	protected float m_fNextGuard;
	protected bool m_bGuardHold;
	protected float m_fNextDebug;
	protected bool m_bReleased;
	protected bool m_bPressed;
	protected IEntity m_Target;
	protected vector m_vAim;
	protected vector m_vSpread;
	protected vector m_vBias;		// correction of the steered point, metres per metre of range (an angle: it holds as the range closes)
	protected float m_fBurstUntil;
	protected vector m_vDir;
	protected vector m_vRollIn;
	protected int m_iShots;	//!< passes the trigger was used on (test / log)
	protected bool m_bFiredThisPass;
	protected bool m_bWeaponReady;
	protected bool m_bRadio;
	protected bool m_bRadioCleared;
	protected bool m_bRadioPrimaryLoaded;
	protected float m_fRadioHalfWidth;
	protected float m_fNextSearch;
	protected bool m_bFlyover;
	protected bool m_bFlownOver;
	protected vector m_vSmoke;
	protected float m_fSmokeRadius;
	protected vector m_vHit;		// NoseMiss: where a round fired now comes down
	protected bool m_bHitKnown;		// m_vHit is worked out (nose below the horizon, the rounds reach the ground)
	static const float SMOKE_MARGIN = 15;	// allowance for the spread of a burst around its predicted impact, metres

	//! Radio options belong to this sortie only. Placed missions keep their configured guard.
	void ConfigureRadio(bool cleared, float halfWidth = 0, bool flyover = false)
	{
		m_bRadio = true;
		m_bRadioCleared = cleared;
		m_fRadioHalfWidth = halfWidth;
		if (m_eTarget == R3D_EAirAttackTarget.ENEMY_BUILDING && m_fRadioHalfWidth <= 0)
			m_fRadioHalfWidth = 50;
		m_bFlyover = flyover;
		m_bFlownOver = false;
		m_fNextSearch = 0;
		m_fSmokeRadius = 0;
	}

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

	void EndRadio()
	{
		m_bRadio = false;
		m_bRadioCleared = false;
		m_fRadioHalfWidth = 0;
		m_bFlyover = false;
		m_fSmokeRadius = 0;
		if (m_Impacts)
			m_Impacts.Stop();
	}

	//! The flight ended mid-attack. A lost aircraft must not keep the trigger held or the round tracker running.
	override void Stop(R3D_AirMissionRun run)
	{
		UnwatchLaunch();
		UnwatchBurst();
		if (run.GetAircraft() && run.GetInput())
		{
			ReleaseWeapons(run);
			run.GetInput().CancelStores();
		}
		m_fBurstUntil = 0;
		m_bMissilePass = false;
		if (m_Impacts)
			m_Impacts.Stop();
	}

	void AbortRadio(R3D_AirMissionRun run)
	{
		ReleaseWeapons(run);
		if (run.GetInput())
			run.GetInput().CancelStores();
		// Let the gun tracker credit the last round the rack releases after the trigger goes up.
		if (m_Impacts)
			GetGame().GetCallqueue().CallLater(m_Impacts.Stop, 500);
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
	override void Begin(R3D_AirMissionRun run)
	{
		m_ePhase = R3D_EAirAttackPhase.SETUP;
		m_iPass = 0;
		m_Target = null;	// a replayed mission looks again
		m_vPassCorr = vector.Zero;
		m_iShots = 0;
		UnwatchLaunch();
		m_iMissilesFired = 0;
		m_iMissileGroup = -2;
		m_fGiveUp = run.Now() + m_fTimeout * Math.Max(1, m_iPasses);
		m_iMissileStep = 0;
		SelectPrimary(run);
	}

	protected void SelectPrimary(R3D_AirMissionRun run)
	{
		m_bWeaponReady = run.GetInput() && run.GetInput().SetAutopilotWeaponGroup(m_iWeaponGroup);
		if (!m_bWeaponReady)
			run.Fail(string.Format("Attack: the aircraft has no weapon group %1", m_iWeaponGroup));
	}

	override bool Update(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		if (!ap || !run.GetAircraft() || !m_bWeaponReady)
		{
			if (m_Impacts)
				m_Impacts.Stop();
			return true;
		}
		if (run.Now() > m_fGiveUp)
		{
			ReleaseWeapons(run);
			if (run.GetInput())
				run.GetInput().CancelStores();
			if (m_Impacts)
				m_Impacts.Stop();
			run.Fail("Attack: timed out");
			return true;
		}
		switch (m_ePhase)
		{
			case R3D_EAirAttackPhase.SETUP:
				PickTarget(run, false);
				// A convoy may enter a radio square after the IP. Look again on approach.
				if ((!m_bRadio || m_fRadioHalfWidth <= 0 || m_Target || m_eTarget == R3D_EAirAttackTarget.POINT) && !CanFlyPass(run))
					return true;
				SetUpPass(run);
				return false;
			case R3D_EAirAttackPhase.FLYOVER:
				UpdateFlyover(run, ap);
				return false;
			case R3D_EAirAttackPhase.INBOUND:
				UpdateInbound(run, ap);
				return false;
			case R3D_EAirAttackPhase.AIM:
				return UpdateAim(run, ap);
			case R3D_EAirAttackPhase.OUTBOUND:
				if (run.Now() >= m_fNextDebug && run.GetAircraft().GetPhysics())
				{
					m_fNextDebug = run.Now() + 15;
					vector rel = run.GetAircraft().GetOrigin() - m_vAim;
					run.Log(string.Format("Attack around: %1 m along / %2 m beside the attack line from the aim point, %3 km/h, mode %4", Math.Round(vector.Dot(rel, m_vDir)), Math.Round(rel[0] * m_vDir[2] - rel[2] * m_vDir[0]), Math.Round(run.GetAircraft().GetPhysics().GetVelocity().Length() * 3.6), typename.EnumToString(R3D_EAutopilotMode, ap.GetMode())));
				}
				// Only test the roll-in plane on the final leg. We start the circuit beyond it.
				if (ap.GetRouteIndex() >= m_iReturnRouteLastIndex || ap.GetMode() != R3D_EAutopilotMode.ROUTE)
					UpdateInbound(run, ap);
				return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void SetUpPass(R3D_AirMissionRun run)
	{
		// a line-up point 5 km before the roll-in (a turn at attack speed is wide), so the aircraft is on the attack heading when the dive starts
		vector lineUp = m_vRollIn - m_vDir * 5000;
		if (m_bRadio && m_bFlyover)
		{
			ReleaseWeapons(run);
			vector over = run.GetMission().GetOrigin() + Vector(0, m_fRollInHeight, 0);
			lineUp = over - m_vDir * (m_fRollInDistance + 5000);
			run.GetAutopilot().EngageRoute({lineUp, over, over + m_vDir * 3000}, Speed(run));
			m_ePhase = R3D_EAirAttackPhase.FLYOVER;
			run.Log("CAS: flyover, weapons safe");
			return;
		}
		run.GetAutopilot().EngageRoute({lineUp, m_vRollIn, m_vAim + Vector(0, m_fRollInHeight, 0)}, Speed(run));
		m_ePhase = R3D_EAirAttackPhase.INBOUND;
	}

	//! Cross at altitude before reusing the normal turn for another approach. This never enters AIM or spends a pass.
	protected void UpdateFlyover(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		SearchOnApproach(run);
		vector rel = run.GetAircraft().GetOrigin() - run.GetMission().GetOrigin();
		if (vector.Dot(rel, m_vDir) < 100)
		{
			if (ap.GetMode() != R3D_EAutopilotMode.ROUTE)
				run.RequestEgress();
			return;
		}
		m_bFlownOver = true;
		run.Log("CAS: flyover complete, returning for identification");
		PickTarget(run, true);
		ReturnToRollIn(run, ap);
	}

	protected void ReturnToRollIn(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		vector side = Vector(m_vDir[2], 0, -m_vDir[0]);
		vector outPt = m_vAim + m_vDir * 2000 + side * 1500;
		vector back = m_vRollIn - m_vDir * 6500 + side * 2500;
		// Lead the turn by the route's turn-radius allowance. Aiming at the line itself
		// carries us across it, still banking back right as the dive starts.
		float lead = Math.Min(ap.TurnRadius(Speed(run)) * 0.4, 1250);
		vector lineUp = m_vRollIn - m_vDir * 5000 + side * lead;
		// out at the pull-out height (a point far above would make the autopilot ease its bank), the climb after
		outPt[1] = Math.Max(run.GetAircraft().GetOrigin()[1], m_vAim[1] + 150);
		back[1] = m_vAim[1] + m_fRollInHeight;
		lineUp[1] = back[1];
		// Track the bearing to the target through roll-in. Chasing a nearby waypoint
		// magnifies any remaining cross-track error into a last-second heading change.
		array<vector> returnRoute = {outPt, back, lineUp, m_vAim + Vector(0, m_fRollInHeight, 0)};
		m_iReturnRouteLastIndex = returnRoute.Count() - 1;
		ap.EngageRoute(returnRoute, Speed(run));
		m_ePhase = R3D_EAirAttackPhase.OUTBOUND;
	}

	//! The target for this pass (a live vehicle first while missiles are left, else the nearest live enemy) and the
	//! aim point; keepDir keeps the attack heading of the passes before
	protected void PickTarget(R3D_AirMissionRun run, bool keepDir)
	{
		int wp = run.GetIndex();
		vector p = run.GetWaypointPos(wp);
		if (m_iTargetPoint == -2)
			p = run.GetMission().GetOrigin();
		else if (m_iTargetPoint >= 0 && m_iTargetPoint < run.GetMission().CountWaypoints())
			p = run.GetWaypointPos(m_iTargetPoint);
		BaseWorld world = run.GetAircraft().GetWorld();
		// A vehicle found in the radio square stays the target while it may still be followed; a fresh search would
		// only look inside the square and lose it.
		if (!TrackingVehicle(run))
			m_Target = Acquire(run, p);
		if (m_Target)
			p = TargetPoint(m_Target);
		m_vAim = GroundAim(world, p);
		m_vSpread = vector.Zero;
		if (m_fSpread > 0 && (!m_bRadio || m_fRadioHalfWidth <= 0))
		{
			float ang = Math.RandomFloat(0, Math.PI2);
			float r = m_fSpread * Math.Sqrt(Math.RandomFloat01());
			m_vSpread = Vector(Math.Cos(ang) * r, 0, Math.Sin(ang) * r);
			m_vAim = GroundAim(world, m_vAim + m_vSpread);
		}
		if (keepDir)
		{
			// same heading as before
		}
		else if (m_fHeading >= 0)
			m_vDir = Vector(Math.Sin(m_fHeading * Math.DEG2RAD), 0, Math.Cos(m_fHeading * Math.DEG2RAD));
		else
		{
			vector from = run.GetAircraft().GetOrigin();
			if (m_iTargetPoint == -1 && wp > 0)
				from = run.GetWaypointPos(wp - 1);
			m_vDir = m_vAim - from;
			m_vDir[1] = 0;
			m_vDir.Normalize();
		}
		m_vRollIn = m_vAim - m_vDir * m_fRollInDistance;
		m_vRollIn[1] = m_vAim[1] + m_fRollInHeight;
		string what = "the point";
		if (m_Target && m_Target.GetPrefabData())
			what = m_Target.GetPrefabData().GetPrefabName();
		else if (m_bRadio && m_eTarget != R3D_EAirAttackTarget.POINT)
			what = "searching the grid";
		run.Log(string.Format("Attack pass %1/%2 on %3 at %4, heading %5", m_iPass + 1, m_iPasses, what, R3D_AirMissionEntity.Grid(m_vAim), Math.Round(m_vDir.ToYaw())));
	}

	protected void UpdateInbound(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		SearchOnApproach(run);
		vector to = m_vRollIn - run.GetAircraft().GetOrigin();
		to[1] = 0;
		if (vector.Dot(to, m_vDir) <= 0 || to.Length() < 300 || ap.GetMode() != R3D_EAutopilotMode.ROUTE)
			StartDive(run, ap);
	}

	protected void StartDive(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		// A radio target may have gone during the long return turn. Reacquire before committing.
		if (!RadioTargetValid(run))
			PickTarget(run, true);
		if (!CanFlyPass(run))
		{
			run.RequestEgress();
			return;
		}
		if (m_bRadio && m_Target)
			m_vAim = GroundAim(run.GetAircraft().GetWorld(), TargetPoint(m_Target) + m_vSpread);
		m_bMissilePass = MissileTarget(run);
		m_iMissilesBefore = m_iMissilesFired;
		m_iMissileStep = 0;
		m_fMissileAt = 0;
		m_bFiredThisPass = false;
		m_bReleased = false;
		m_bPressed = false;
		m_bGuardHold = false;
		m_fNextGuard = 0;
		m_vBias = vector.Zero;
		m_vGunOffset = vector.Zero;
		m_fBurstUntil = 0;
		m_fNextDebug = 0;
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD)
		{
			if (!m_Impacts)
				m_Impacts = new R3D_GunImpactTracker();
			m_Impacts.Start(run.GetAircraft(), run);	// (again on a replayed mission: its aircraft)
		}
		if (m_Impacts)
			m_Impacts.NewPass();
		ap.EngageAim(m_vAim, m_fFloor, Speed(run));
		m_ePhase = R3D_EAirAttackPhase.AIM;
	}

	//! True when the action is done
	protected bool UpdateAim(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		if (m_Target)
			m_vAim = GroundAim(run.GetAircraft().GetWorld(), TargetPoint(m_Target) + m_vSpread);
		bool hitBefore = m_bHitKnown;
		vector hitWas = m_vHit;
		float miss = NoseMiss(run.GetAircraft());
		vector steer = NoseOnAim(run.GetAircraft());
		if (!m_bGunAimed)
			steer = steer + m_vBias * vector.Distance(run.GetAircraft().GetOrigin(), m_vAim);	// the nose line's slow correction
		ap.SetAimPoint(steer);
		bool aiming = ap.GetMode() == R3D_EAutopilotMode.AIM && !ap.IsAimPullingOut();
		if (!aiming)
		{
			ReleaseWeapons(run);
			if (ap.GetMode() == R3D_EAutopilotMode.AIM)
				return false;	// pulling out
			if (m_Impacts)
			{
				run.Log(string.Format("Attack impacts pass %1: %2", m_iPass + 1, m_Impacts.Report(m_vAim, m_vDir)));
				// the next pass aims off by most of the miss this one saw (a pilot walking the rounds onto the target)
				if (m_iPass + 1 < m_iPasses && m_Impacts.m_iLastCount >= 8 && !R3D_TestSwitch.IsOn("r3dCasNoWalk"))
				{
					vector missMedian = m_Impacts.m_vLastMedian;
					// The initial approach has a different turn-in. Learn its range error, but
					// learn lateral trim only between passes flown around the same racetrack.
					if (m_iPass == 0)
						missMedian = m_vDir * vector.Dot(missMedian, m_vDir);
					m_vPassCorr = m_vPassCorr - missMedian * 0.8;
					if (m_vPassCorr.Length() > 40)
						m_vPassCorr = m_vPassCorr.Normalized() * 40;
					run.Log(string.Format("Attack: next pass aims %1 m off the target to walk the rounds on", Math.Round(m_vPassCorr.Length())));
				}
			}
			m_iPass++;
			if (m_iPass >= m_iPasses)
			{
				if (m_Impacts)
					m_Impacts.Stop();
				run.Log(string.Format("Attack: %1 pass(es) flown, weapons used on %2", m_iPass, m_iShots));
				return true;
			}
			// the next pass: a new target if this one is down (same attack heading), then around a racetrack: out
			// ahead, a turn about, back alongside the attack line, and onto it before the roll-in point
			PickTarget(run, true);
			if (!CanFlyPass(run))
			{
				if (m_Impacts)
					m_Impacts.Stop();
				return true;
			}
			ReturnToRollIn(run, ap);
			return false;
		}
		// A target-specific radio order never falls back to shooting the grid, even during a minimum burst.
		if (!RadioTargetValid(run) || ProtectedBySmoke(m_vAim))
		{
			ReleaseWeapons(run);
			m_fBurstUntil = 0;
			m_fNextGuard = 0;
			SearchOnApproach(run);
			return false;
		}
		// Refresh the guard just before the missile press, even if the last scan was less than a second ago.
		bool aboutToPress = m_iMissileStep == 1 && run.Now() >= m_fMissileAt;
		if (!m_bRadioCleared && m_fFriendlyGuard > 0 && (aboutToPress || run.Now() >= m_fNextGuard))
		{
			m_fNextGuard = run.Now() + 1;
			bool hold = FriendlyNear(run, m_vAim, m_fFriendlyGuard);
			if (hold && !m_bGuardHold)
				run.Log("Attack: friendlies near the target, holding fire");
			m_bGuardHold = hold;
		}
		float slant = vector.Distance(run.GetAircraft().GetOrigin(), m_vAim);	// to the target, not the corrected point steered to
		if (run.Now() >= m_fNextDebug)
		{
			m_fNextDebug = run.Now() + 0.5;
			vector v = run.GetAircraft().GetPhysics().GetVelocity();
			vector to = m_vAim - run.GetAircraft().GetOrigin();
			float off = Math.Acos(Math.Clamp(vector.Dot(v.Normalized(), to.Normalized()), -1, 1)) * Math.RAD2DEG;
			vector nose = run.GetAircraft().GetTransformAxis(2);
			vector vn = v.Normalized();
			float dPitch = (Math.Asin(nose[1]) - Math.Asin(vn[1])) * Math.RAD2DEG;
			float dYaw = SCR_Math.DeltaAngle(vn.ToYaw(), nose.ToYaw());
			run.Log(string.Format("Attack aim: slant %1 m, path off %2 deg, nose %3 deg up / %4 deg right of the path, nose line meets the ground %5 m from the aim point, aimed %6, rounds predicted %7, steering correction %8 m, %9", Math.Round(slant), off, dPitch, dYaw, Math.Round(miss), ap.IsAimed(m_fAimTolerance), m_bGunAimed, Math.Round(m_vBias.Length() * to.Length()), m_vMissDbg));
		}
		if (UpdateMissile(run, slant))
			return false;	// the missile has the trigger this moment
		if (m_bRadio && !m_bRadioPrimaryLoaded)
			return false;
		bool onTarget = ap.IsAimed(m_fAimTolerance);
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD)
		{
			float radius = m_fFireRadius;
			if (m_bGunAimed)
				radius = Math.Min(radius, m_fGunFireRadius);	// the predicted impact is much closer to where the rounds go
			onTarget = miss >= 0 && miss <= radius;
		}
		// The friendly smoke is protected from the rounds, not only from the aim point: stop a burst that is walking
		// towards it, minimum burst or not.
		// The trigger stays as it is until the next update, so allow for the landing point moving on as fast as it
		// just did.
		bool smokeHold;
		if (m_bRadio && m_fSmokeRadius > 0)
			smokeHold = !m_bHitKnown || !hitBefore || ProtectedBySmoke(m_vHit, SMOKE_MARGIN + vector.DistanceXZ(m_vHit, hitWas));
		if (smokeHold || m_bGuardHold)
			m_fBurstUntil = 0;	// a later burst has to come onto the target again
		bool inWindow = !m_bGuardHold && !smokeHold && onTarget && slant > 0 && slant <= m_fFireMax;
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD)
		{
			// After a missile attempt the rack may still be on its way back to the gun: no burst has begun then.
			bool ready = GroupReady(run, m_iWeaponGroup);
			if (!ready)
				m_fBurstUntil = 0;
			bool fire = ready && inWindow && slant >= m_fFireMin;
			if (fire && m_fBurstUntil == 0)
				m_fBurstUntil = run.Now() + m_fMinBurst;
			if (!fire && run.Now() < m_fBurstUntil && !m_bGuardHold && !smokeHold && slant >= m_fFireMin)
				fire = true;
			Trigger(run, fire);
		}
		else
		{
			// one press: held for a tick, then released
			if (m_bPressed)
			{
				Trigger(run, false);
				m_bPressed = false;
			}
			else if (inWindow && !m_bReleased && GroupReady(run, m_iWeaponGroup))
			{
				Trigger(run, true);
				m_bPressed = true;
				m_bReleased = true;
			}
		}
		return false;
	}

	//! The autopilot points the flight path; the fixed gun points along the nose, which sits above the flight
	//! path. The point handed to the autopilot is lowered by that angle, so the nose ends up on m_vAim.
	protected vector NoseOnAim(IEntity aircraft)
	{
		Physics ph = aircraft.GetPhysics();
		if (!ph || m_eWeapon != R3D_EAirAttackWeapon.TRIGGER_HELD)
			return m_vAim;
		vector v = ph.GetVelocity();
		if (v.Length() < 10)
			return m_vAim;
		if (m_bGunAimed)
			return m_vAim + m_vPassCorr - m_vGunOffset;	// the gun solution's (NoseMiss): the rounds come down on the aim point
		// the nose's offset from the flight path (up and sideways), carried out to the target's range
		vector nose = aircraft.GetTransformAxis(2);
		vector to = m_vAim - aircraft.GetOrigin();
		float range = to.Length();
		vector shift = (v.Normalized() - nose) * range;
		float most = range * Math.Tan(15 * Math.DEG2RAD);
		if (shift.Length() > most)
			shift = shift.Normalized() * most;
		vector p = m_vAim + shift;
		return p;
	}

	//------------------------------------------------------------------------------------------------
	// Missile pass on a vehicle: the TV seeker is locked onto it inside m_fMissileMax, the missile group selected,
	// the trigger pressed once (the round homes by itself), then the gun group again for the rest of the dive.

	protected R3D_TVSeekerComponent Seeker(R3D_AirMissionRun run)
	{
		return R3D_TVSeekerComponent.Cast(run.GetAircraft().FindComponent(R3D_TVSeekerComponent));
	}

	//! Index of the weapon group whose name contains m_sMissileGroup (-1: none on this aircraft)
	protected int MissileGroup(R3D_AirMissionRun run)
	{
		if (m_iMissileGroup != -2)
			return m_iMissileGroup;
		m_iMissileGroup = -1;
		if (m_sMissileGroup.IsEmpty() || !run.GetAircraft())
			return -1;
		SCR_FireModeManagerComponent fireModes;
		R3D_StoresFire.FindRack(run.GetAircraft(), fireModes);
		FireModeManagerComponentClass data;
		if (fireModes)
			data = fireModes.GetPrefabData();
		if (!data)
			return -1;
		for (int i = 0; i < data.GetNumberOfWeaponsGroups(); i++)
		{
			if (data.GetWeaponsGroupName(i).Contains(m_sMissileGroup))
			{
				m_iMissileGroup = i;
				break;
			}
		}
		run.Log(string.Format("Attack: missile group '%1' is %2", m_sMissileGroup, m_iMissileGroup));
		return m_iMissileGroup;
	}

	protected bool MissilesAvailable(R3D_AirMissionRun run)
	{
		int group = MissileGroup(run);
		if (group < 0 || m_iMissilesFired >= m_iMissiles)
			return false;
		return !m_bRadio || (Seeker(run) && GroupLoaded(run, group));
	}

	protected bool MissileTarget(R3D_AirMissionRun run)
	{
		return Vehicle.Cast(m_Target) && MissilesAvailable(run) && Seeker(run);
	}

	//! The rack really is on this group and has something left in it. A group change is only a request.
	protected static bool GroupReady(R3D_AirMissionRun run, int group)
	{
		SCR_FireModeManagerComponent modes;
		if (!R3D_StoresFire.FindRack(run.GetAircraft(), modes) || !modes || group < 0)
			return false;
		FireModeManagerComponentClass data = modes.GetPrefabData();
		if (!data || group >= data.GetNumberOfWeaponsGroups())
			return false;
		array<int> wanted = {};
		array<int> current = {};
		data.GetWeaponIndices(group, wanted);
		modes.GetCurrentWeaponIndices(current);
		if (wanted.IsEmpty() || wanted.Count() != current.Count())
			return false;
		foreach (int id : wanted)
		{
			if (!current.Contains(id))
				return false;
		}
		return GroupLoaded(run, group);
	}

	protected IEntity m_LaunchFrom;	// waiting for this aircraft's missile to leave the rack

	//! The press is only a request. Count the missile when it really leaves.
	protected void WatchLaunch(IEntity aircraft)
	{
		UnwatchLaunch();
		m_LaunchFrom = aircraft;
		R3D_StoresFire.s_OnStoreLaunched.Insert(OnMissileLaunched);
	}

	protected void UnwatchLaunch()
	{
		m_LaunchFrom = null;
		R3D_StoresFire.s_OnStoreLaunched.Remove(OnMissileLaunched);
	}

	protected void OnMissileLaunched(IEntity aircraft, IEntity projectile, IEntity store)
	{
		if (!m_LaunchFrom || aircraft != m_LaunchFrom)
			return;
		m_iMissilesFired++;
		UnwatchLaunch();
	}

	void ~R3D_AirAction_Attack()
	{
		UnwatchBurst();
		if (R3D_StoresFire.s_OnStoreLaunched)
			R3D_StoresFire.s_OnStoreLaunched.Remove(OnMissileLaunched);
	}

	protected bool MissileSelected()
	{
		return m_iMissileStep == 1 || m_iMissileStep == 2;
	}

	//! Pull-out, a broken lock and a normal release all give the rack back to the primary group.
	protected void ReleaseWeapons(R3D_AirMissionRun run)
	{
		if (!MissileSelected())
		{
			Trigger(run, false);
			return;
		}
		if (run.GetInput())
			run.GetInput().SetAutopilotFire(false);
		m_iMissileStep = 3;
		SelectPrimary(run);
	}

	//! True while the missile sequence has the trigger (the gun waits)
	protected bool UpdateMissile(R3D_AirMissionRun run, float slant)
	{
		if (!m_bMissilePass || m_iMissileStep >= 3)
			return false;
		ADM_AirplaneInput input = run.GetInput();
		R3D_TVSeekerComponent seeker = Seeker(run);
		if (MissileSelected())
		{
			// A lock can disappear during the delay between group selection and the press.
			if (!input || m_bGuardHold || !seeker || !m_Target || IsDestroyed(m_Target) ||
				(m_iMissileStep == 1 && (seeker.GetTargetEntity() != m_Target || slant < m_fMissileMin || slant > m_fMissileMax)))
			{
				ReleaseWeapons(run);
				return true;	// wait a tick before the primary trigger can press again
			}
		}
		else if (m_bGuardHold || !input || !seeker || !m_Target || IsDestroyed(m_Target))
			return false;
		float now = run.Now();
		switch (m_iMissileStep)
		{
			case 0:
			{
				if (slant <= 0 || slant > m_fMissileMax || now < m_fMissileAt)
					return false;
				if (slant < m_fMissileMin)
				{
					m_iMissileStep = 3;	// too close by now: the gun only this pass
					return false;
				}
				m_fMissileAt = now + 0.5;
				vector spot = m_Target.GetOrigin() + "0 1 0";
				if (!seeker.ServerLockAt(spot) || seeker.GetTargetEntity() != m_Target)
					return false;
				// Stores fire on a rising edge. End any gun burst before the group changes.
				Trigger(run, false);
				m_fBurstUntil = 0;
				if (!input.SetAutopilotWeaponGroup(MissileGroup(run)))
				{
					m_iMissileStep = 3;
					return true;
				}
				m_iMissileStep = 1;
				m_fMissileAt = now + 0.4;
				return true;
			}
			case 1:
			{
				if (now < m_fMissileAt)
					return true;
				// A group request can be accepted while the rack is still on the gun.
				if (!R3D_StoresFire.HasGroupStores(run.GetAircraft()) || !GroupReady(run, MissileGroup(run)))
				{
					ReleaseWeapons(run);
					return true;
				}
				WatchLaunch(run.GetAircraft());
				input.SetAutopilotFire(true);
				RecordFiredPass();
				run.Log(string.Format("Attack: missile %1 of %2 fired at %3 m, locked on %4", m_iMissilesFired + 1, m_iMissiles, Math.Round(slant), m_Target));
				m_iMissileStep = 2;
				m_fMissileAt = now + 0.3;
				return true;
			}
			case 2:
			{
				if (now < m_fMissileAt)
					return true;
				ReleaseWeapons(run);
				return true;
			}
		}
		return false;
	}

	//! Where the nose line meets the aim point's height, as a distance from the aim point (-1: nose not below the
	//! horizon). For the gun, the error is also fed back into m_vBias, a slow correction of the point the
	//! autopilot steers to, so a steady offset between the nose and the flight path is trimmed out over the dive.
	protected float NoseMiss(IEntity aircraft)
	{
		vector o = aircraft.GetOrigin();
		vector nose = aircraft.GetTransformAxis(2);
		m_bGunAimed = false;
		m_bHitKnown = false;
		if (nose[1] > -0.05)
			return -1;
		vector hit = o + nose * ((m_vAim[1] - o[1]) / nose[1]);
		// the gun: where a round fired now comes down (muzzle, its speed plus the aircraft's, gravity, drag), not the
		// straight nose line (the rounds fell short of it and carried the aircraft's own sideways drift)
		vector mp, md;
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD && m_fGunSpeed > 0 && !MissileSelected() && aircraft.GetPhysics() && R3D_GunSolution.Muzzle(aircraft, mp, md))	// (-r3dCasNoGunsight: the nose line, for comparison)
		{
			float tof;
			vector impact = R3D_GunSolution.PredictImpact(mp, aircraft.GetPhysics().GetVelocity() + md * m_fGunSpeed, m_fGunDrag, m_vAim[1], tof);
			m_bGunAimed = tof > 0 && !R3D_TestSwitch.IsOn("r3dCasNoGunsight");
			// for the friendly smoke: on the real terrain, and off the attack line too
			m_bHitKnown = m_fSmokeRadius > 0 && LandingPoint(aircraft, m_vHit);
			if (m_Impacts)
				m_Impacts.m_vPredictNow = impact;
			m_vMissDbg = impact - m_vAim;
			// the flight path's own ground point: the autopilot steers that, so it is sent the aim point less the
			// rounds' offset from it (gravity drop, the gun's angle to the path), worked out afresh every update
			vector vel = aircraft.GetPhysics().GetVelocity();
			// as an angle: the rounds' direction off the flight path's, taken off the line to the aim point. (As a
			// ground offset from where the path meets the ground it blew up on a shallow path: early in a long run-in
			// that point lay kilometres beyond, the capped offset pulled the steering hundreds of metres to the side
			// and passes 2-4 never came on the target.)
			// only once the path is near the target: far off, in the turn onto it, the rounds' bend swings with the bank and
			// the sideslip, the steering chased it and the path hung 10 deg off for the whole dive (passes 2-4 from a
			// racetrack turn-in). Until then the nose line steers, which converges
			if (m_bGunAimed && vel.Length() > 10)
			{
				float offPath = Math.Acos(Math.Clamp(vector.Dot(vel.Normalized(), (m_vAim - o).Normalized()), -1, 1)) * Math.RAD2DEG;
				if (offPath > 6)
					m_bGunAimed = false;
			}
			if (m_bGunAimed && vel.Length() > 10)
			{
				hit = impact;	// keep the nose intersection for both steering and firing until the solution is valid
				vector bend = (impact - o).Normalized() - vel.Normalized();
				if (bend.Length() > 0.26)
					bend = bend.Normalized() * 0.26;	// at most 15 deg
				vector toAim = m_vAim + m_vPassCorr - o;
				vector steerDir = (toAim.Normalized() - bend).Normalized();
				m_vGunOffset = m_vAim + m_vPassCorr - (o + steerDir * toAim.Length());
			}
			else
				m_bGunAimed = false;	// no fresh solution: the nose line instead
		}
		if (m_eWeapon != R3D_EAirAttackWeapon.TRIGGER_HELD)
		{
			m_vHit = hit;
			m_bHitKnown = true;
		}
		vector err = m_vAim - hit;
		if (m_bGunAimed)
			err = err + m_vPassCorr;	// the walked-on aim point
		err[1] = 0;
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD && !m_bGunAimed && vector.Distance(o, m_vAim) < m_fFireMax + 1500)
		{
			float range = Math.Max(vector.Distance(o, m_vAim), 300);
			m_vBias = m_vBias + err * (0.15 / range);
			if (m_vBias.Length() > 0.1)
				m_vBias = m_vBias.Normalized() * 0.1;
		}
		return err.Length();
	}

	//! Where a round fired now first meets the ground or an object
	protected bool LandingPoint(IEntity aircraft, out vector hit)
	{
		vector mp, md;
		if (m_fGunSpeed <= 0 || !aircraft || !aircraft.GetPhysics() || !R3D_GunSolution.Muzzle(aircraft, mp, md))
			return false;
		return R3D_GunSolution.TerrainImpact(aircraft.GetWorld(), mp, aircraft.GetPhysics().GetVelocity() + md * m_fGunSpeed, m_fGunDrag, hit);
	}

	protected R3D_AirMissionRun m_BurstRun;	// a burst with friendly smoke about, checked on every frame

	protected void WatchBurst(R3D_AirMissionRun run)
	{
		UnwatchBurst();
		if (!m_bRadio || m_fSmokeRadius <= 0 || m_eWeapon != R3D_EAirAttackWeapon.TRIGGER_HELD || MissileSelected())
			return;
		m_BurstRun = run;
		GetGame().GetCallqueue().CallLater(CheckBurst, 0, true);
	}

	protected void UnwatchBurst()
	{
		m_BurstRun = null;
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(CheckBurst);
	}

	//! The mission updates four times a second and the trigger stays held in between, while the nose moves on.
	protected void CheckBurst()
	{
		if (!m_BurstRun || !m_BurstRun.GetInput() || !m_BurstRun.GetInput().IsAutopilotFiring())
		{
			UnwatchBurst();
			return;
		}
		vector hit;
		if (LandingPoint(m_BurstRun.GetAircraft(), hit) && !ProtectedBySmoke(hit, SMOKE_MARGIN))
			return;
		m_fBurstUntil = 0;
		Trigger(m_BurstRun, false);
	}

	protected void Trigger(R3D_AirMissionRun run, bool held)
	{
		ADM_AirplaneInput input = run.GetInput();
		if (!input || input.IsAutopilotFiring() == held)
			return;
		// an order from a player for the gun must not release stores through a wrongly numbered weapon group
		input.SetAutopilotFire(held, m_bRadio && m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD && !MissileSelected());
		if (held)
			WatchBurst(run);
		else
			UnwatchBurst();
		if (m_Impacts)
			m_Impacts.m_bFiring = held;
		if (held)
		{
			RecordFiredPass();
			run.Log(string.Format("Attack: firing at %1 m, rounds %2", Math.Round(run.GetAutopilot().AimSlantRange()), RoundsLeft(run)));
		}
		else
			run.Log(string.Format("Attack: trigger released, rounds %1", RoundsLeft(run)));
	}

	//! Check the whole group without changing the rack selection. A spent station can have a loaded partner.
	//! gunsOnly: released stores (R3D_StoresFire) do not count
	protected static bool GroupLoaded(R3D_AirMissionRun run, int group, bool gunsOnly = false)
	{
		SCR_FireModeManagerComponent modes;
		TurretControllerComponent rack = R3D_StoresFire.FindRack(run.GetAircraft(), modes);
		if (!rack || !rack.GetWeaponManager() || !modes || group < 0)
			return false;
		FireModeManagerComponentClass data = modes.GetPrefabData();
		if (!data || group >= data.GetNumberOfWeaponsGroups())
			return false;
		bool guns;
		array<int> ids = {};
		data.GetWeaponIndices(group, ids);
		array<WeaponSlotComponent> slots = {};
		rack.GetWeaponManager().GetWeaponsSlots(slots);
		foreach (int id : ids)
		{
			if (!slots.IsIndexValid(id) || !slots[id].GetWeaponEntity())
				continue;
			BaseWeaponComponent weapon = BaseWeaponComponent.Cast(slots[id].GetWeaponEntity().FindComponent(BaseWeaponComponent));
			if (!weapon || !weapon.GetCurrentMuzzle())
				continue;
			BaseMuzzleComponent muzzle = weapon.GetCurrentMuzzle();
			// (one store in the group, spent or not, and the trigger releases stores, not the gun)
			if (gunsOnly && (RocketEjectorMuzzleComponent.Cast(muzzle) || MuzzleInMagComponent.Cast(muzzle)))
				return false;
			if (muzzle.GetAmmoCount() <= 0)
				continue;
			if (!gunsOnly)
				return true;
			guns = true;
		}
		return guns;
	}

	protected bool CanFlyPass(R3D_AirMissionRun run)
	{
		if (!m_bRadio)
			return m_eTarget != R3D_EAirAttackTarget.ENEMY_BUILDING;
		if (!RadioTargetValid(run))
		{
			run.Log("Attack: no matching target, leaving the area");
			return false;
		}
		m_bRadioPrimaryLoaded = GroupLoaded(run, m_iWeaponGroup, m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD);
		if (m_bRadioPrimaryLoaded || (Vehicle.Cast(m_Target) && MissilesAvailable(run)))
			return true;
		run.Log("Attack: no usable ammunition, leaving the area");
		return false;
	}

	//! Rounds left in the selected group's first weapon (log)
	static int RoundsLeft(R3D_AirMissionRun run)
	{
		SCR_FireModeManagerComponent fireModes;
		TurretControllerComponent rack = R3D_StoresFire.FindRack(run.GetAircraft(), fireModes);
		if (!rack || !rack.GetWeaponManager() || !fireModes)
			return -1;
		array<WeaponSlotComponent> slots = {};
		rack.GetWeaponManager().GetWeaponsSlots(slots);
		array<int> ids = {};
		fireModes.GetCurrentWeaponIndices(ids);
		if (ids.IsEmpty() || !slots.IsIndexValid(ids[0]) || !slots[ids[0]].GetWeaponEntity())
			return -1;
		BaseWeaponComponent w = BaseWeaponComponent.Cast(slots[ids[0]].GetWeaponEntity().FindComponent(BaseWeaponComponent));
		if (!w || !w.GetCurrentMuzzle())
			return -1;
		return w.GetCurrentMuzzle().GetAmmoCount();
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

	//------------------------------------------------------------------------------------------------
	protected static Faction s_Own;
	protected static R3D_EAirAttackTarget s_eSearch;
	protected static vector s_vFrom;
	protected static IEntity s_Best;
	protected static float s_fBest;
	protected static bool s_bFriendly;

	protected IEntity FindTarget(R3D_AirMissionRun run, vector p, bool vehiclesOnly = false)
	{
		s_Own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().m_sFaction);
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
		Faction own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().m_sFaction);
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
			return true;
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
		Faction own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().m_sFaction);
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
		s_Own = GetGame().GetFactionManager().GetFactionByKey(run.GetMission().m_sFaction);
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

	protected static bool IsDestroyed(IEntity e)
	{
		SCR_DamageManagerComponent dm = SCR_DamageManagerComponent.Cast(e.FindComponent(SCR_DamageManagerComponent));
		return dm && dm.GetState() == EDamageState.DESTROYED;
	}

	//------------------------------------------------------------------------------------------------
	override void Check(R3D_AirMissionEntity mission, int index, notnull array<string> problems)
	{
		if (m_iPasses < 1)
			problems.Insert(string.Format("WP %1: Attack: no passes", index));
		if (m_fFireMin >= m_fFireMax && m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD)
			problems.Insert(string.Format("WP %1: Attack: the firing window is empty", index));
		float dive = Math.Atan2(m_fRollInHeight, m_fRollInDistance) * Math.RAD2DEG;
		if (dive > 25)
			problems.Insert(string.Format("WP %1: Attack: the roll-in makes a %2 deg dive (the autopilot dives 30 deg at most; leave room to line up)", index, Math.Round(dive)));
	}

	override string Describe()
	{
		return string.Format("Attack x%1 (group %2)", m_iPasses, m_iWeaponGroup);
	}
}
