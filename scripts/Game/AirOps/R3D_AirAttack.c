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
	OUTBOUND,	//!< turning onto the attack line, waiting for the final approach leg
	FLYOVER		//!< unarmed look at the radio grid before the first pass
}

[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Attack : R3D_AirAttackRelease
{
	[Attribute("-1", UIWidgets.EditBox, "Target point: -1 this waypoint, -2 the mission entity's position, n: waypoint n")]
	int m_iTargetPoint;

	[Attribute("0", UIWidgets.EditBox, "Weapon group index on the aircraft's weapons rack (as listed on the rack)")]
	int m_iWeaponGroup;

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

	[Attribute("4", UIWidgets.EditBox, "Aimed when the flight path is within this many degrees of the target")]
	float m_fAimTolerance;

	[Attribute("100", UIWidgets.EditBox, "Trigger held: fire while the nose line meets the ground within this many metres of the aim point")]
	float m_fFireRadius;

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

	[Attribute("40", UIWidgets.EditBox, "Trigger held: fire while the rounds' predicted impact is within this many metres of the aim point (at most the fire radius)")]
	float m_fGunFireRadius;

	protected bool m_bGivenTarget;
	protected vector m_vGivenTarget;

	//! From script: this place on the map is the target, whatever waypoint the attack is started at
	void SetTargetPosition(vector pos)
	{
		m_bGivenTarget = true;
		m_vGivenTarget = pos;
	}

	protected int m_iReturnRouteLastIndex;
	protected int m_iPass;
	protected float m_fGiveUp;
	protected float m_fNextGuard;
	protected float m_fNextDebug;
	protected float m_fLastAimUpdate;
	protected bool m_bReleased;
	protected bool m_bPressed;
	protected vector m_vSpread;
	protected vector m_vDir;
	protected vector m_vRollIn;
	protected bool m_bWeaponReady;
	protected bool m_bRadioCleared;
	protected bool m_bPrimaryLoaded;
	protected bool m_bFlyover;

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
		// no side: it could tell neither whom to attack nor whom to keep clear of
		m_bWeaponReady = false;
		if (!GetGame().GetFactionManager() || !GetGame().GetFactionManager().GetFactionByKey(run.GetMission().GetSide()))
		{
			run.Fail("Attack: the mission's faction is not known, or it has no crew and no faction set");
			return;
		}
		SelectPrimary(run);
	}

	override protected void SelectPrimary(R3D_AirMissionRun run)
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
				// A turn onto the line may start beyond the roll-in plane. Wait for the final leg.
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
		if (!m_bRadio)
		{
			IEntity aircraft = run.GetAircraft();
			float beside = vector.Dot(aircraft.GetOrigin() - m_vRollIn, AttackRight());
			vector heading = aircraft.GetTransformAxis(2);
			heading[1] = 0;
			heading.Normalize();
			if (Math.AbsFloat(beside) > 300 || vector.Dot(heading, m_vDir) < Math.Cos(10 * Math.DEG2RAD))
			{
				array<vector> approach = {};
				EngageTurnIn(run, run.GetAutopilot(), approach, beside);
				return;
			}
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

	protected vector AttackRight()
	{
		return Vector(m_vDir[2], 0, -m_vDir[0]);
	}

	protected void ReturnToRollIn(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		vector side = AttackRight();
		vector outPt = m_vAim + m_vDir * 2000 + side * 1500;
		float beside = 2500;
		vector back = m_vRollIn - m_vDir * 6500 + side * beside;
		// out at the pull-out height (a point far above would make the autopilot ease its bank), the climb after
		outPt[1] = Math.Max(run.GetAircraft().GetOrigin()[1], m_vAim[1] + 150);
		back[1] = m_vAim[1] + m_fRollInHeight;
		array<vector> returnRoute = {outPt, back};
		EngageTurnIn(run, ap, returnRoute, beside);
	}

	protected void EngageTurnIn(R3D_AirMissionRun run, R3D_AutopilotComponent ap, array<vector> route, float beside)
	{
		// Lead on the side we approach from. A heading error alone needn't send us further off the line.
		float lead = Math.Min(ap.TurnRadius(Speed(run)) * 0.4, 1250);
		route.Insert(m_vRollIn - m_vDir * 5000 + AttackRight() * Math.Clamp(beside, -lead, lead));
		// Track the bearing to the target through roll-in. Chasing a nearby waypoint
		// magnifies any remaining cross-track error into a last-second heading change.
		route.Insert(m_vAim + Vector(0, m_fRollInHeight, 0));
		m_iReturnRouteLastIndex = route.Count() - 1;
		ap.EngageRoute(route, Speed(run));
		m_ePhase = R3D_EAirAttackPhase.OUTBOUND;
	}

	//! The target for this pass (a live vehicle first while missiles are left, else the nearest live enemy) and the
	//! aim point; keepDir keeps the attack heading of the passes before
	protected void PickTarget(R3D_AirMissionRun run, bool keepDir)
	{
		int wp = run.GetIndex();
		vector p = run.GetWaypointPos(wp);
		if (m_bGivenTarget)
			p = m_vGivenTarget;
		else if (m_iTargetPoint == -2)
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
		// A planned point (including the fallback when no entity matches) has one reference
		// for all passes. Do not transfer its correction to or from a tracked entity.
		bool pointGun = m_bGivenTarget && !m_bRadio && !m_Target && m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD
			&& m_fGunSpeed > 0 && !R3D_TestSwitch.IsOn("r3dCasNoGunsight");
		if (pointGun != m_bPointGun)
			m_vPassCorr = vector.Zero;
		m_bPointGun = pointGun;
		m_vAim = GroundAim(world, p);
		m_vSpread = vector.Zero;
		if (!m_bPointGun && m_fSpread > 0 && (!m_bRadio || m_fRadioHalfWidth <= 0))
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
			if (m_iTargetPoint == -1 && wp > 0 && !m_bGivenTarget)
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
			if (m_bRadio)
				run.RequestEgress();
			else
				m_bWeaponReady = false;	// finish on the next update if the group emptied on approach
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
		m_vGunTrim = vector.Zero;
		m_fLastAimUpdate = run.Now();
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

	//! Optional comparison with the pass report, in the same signed axes.
	protected void LogPointAim(R3D_AirMissionRun run, vector correction)
	{
		IEntity aircraft = run.GetAircraft();
		ADM_FixedWingSimulation sim = ADM_FixedWingSimulation.Cast(aircraft.FindComponent(ADM_FixedWingSimulation));
		vector wind = vector.Zero;
		if (sim)
			wind = sim.GetWindVector();
		BaseWorld world = aircraft.GetWorld();
		vector right = AttackRight();
		vector a = m_vAim - right * 10;
		vector b = m_vAim + right * 10;
		float rise = world.GetSurfaceY(b[0], b[2]) - world.GetSurfaceY(a[0], a[2]);
		run.Log(string.Format("Attack point %1: predicted along/right %2/%3 m, pass %4/%5 m, trim %6/%7 m, wind %8 m/s, ground rise over 20 m right %9 m",
			m_vAim, vector.Dot(m_vMissDbg, m_vDir), vector.Dot(m_vMissDbg, right), vector.Dot(m_vPassCorr, m_vDir), vector.Dot(m_vPassCorr, right),
			vector.Dot(correction, m_vDir), vector.Dot(correction, right), wind, rise));
	}

	//! True when the action is done
	protected bool UpdateAim(R3D_AirMissionRun run, R3D_AutopilotComponent ap)
	{
		if (m_Target)
			m_vAim = GroundAim(run.GetAircraft().GetWorld(), TargetPoint(m_Target) + m_vSpread);
		bool hitBefore = m_bHitKnown;
		vector hitWas = m_vHit;
		float now = run.Now();
		vector sideTrim;
		float miss = NoseMiss(run.GetAircraft(), Math.Clamp(now - m_fLastAimUpdate, 0, 0.5), sideTrim);
		m_fLastAimUpdate = now;
		float slant = vector.Distance(run.GetAircraft().GetOrigin(), m_vAim);
		vector correction = vector.Zero;
		if (!m_bGunAimed)
		{
			m_vGunTrim = vector.Zero;	// a new solution must settle again
			correction = m_vBias * slant;
		}
		else if (!m_bRadio)
			correction = m_vGunTrim + sideTrim;
		ap.SetAimPoint(NoseOnAim(run.GetAircraft()) + correction);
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
					// A fixed planned point can use both axes from the first pass. Other
					// missions still wait for the repeated approach to learn across the line.
					if (m_iPass == 0 && !m_bPointGun)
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
			if (run.GetInput())
				run.GetInput().CancelStores();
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
		if (run.Now() >= m_fNextDebug)
		{
			m_fNextDebug = run.Now() + 5;
			vector v = run.GetAircraft().GetPhysics().GetVelocity();
			vector to = m_vAim - run.GetAircraft().GetOrigin();
			float off = Math.Acos(Math.Clamp(vector.Dot(v.Normalized(), to.Normalized()), -1, 1)) * Math.RAD2DEG;
			vector nose = run.GetAircraft().GetTransformAxis(2);
			vector vn = v.Normalized();
			float dPitch = (Math.Asin(nose[1]) - Math.Asin(vn[1])) * Math.RAD2DEG;
			float dYaw = SCR_Math.DeltaAngle(vn.ToYaw(), nose.ToYaw());
			if (m_bPointGun)
				dYaw = SCR_Math.FixAngle(nose.ToYaw() - vn.ToYaw(), 180);	// DeltaAngle loses the sign
			string source = "nose line";
			if (m_bGunAimed)
				source = "predicted impact";
			string missText = string.Format("%1 miss %2 m", source, Math.Round(miss));
			run.Log(string.Format("Attack aim: slant %1 m, path off %2 deg, nose %3 deg up / %4 deg right of the path, %5, aimed %6, rounds predicted %7, steering correction %8 m, %9", Math.Round(slant), off, dPitch, dYaw, missText, ap.IsAimed(m_fAimTolerance), m_bGunAimed, Math.Round(correction.Length()), m_vMissDbg));
			if (m_bPointGun && m_bGunAimed && R3D_TestSwitch.IsOn("r3dApAimDebug"))
			{
				m_fNextDebug = now + 1;
				LogPointAim(run, correction);
			}
		}
		if (UpdateMissile(run, slant))
			return false;	// the missile has the trigger this moment
		if (!m_bPrimaryLoaded)
			return false;
		bool onTarget = ap.IsAimed(m_fAimTolerance);
		if (m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD)
		{
			float radius = m_fFireRadius;
			if (m_bGunAimed)
				radius = Math.Min(radius, m_fGunFireRadius);	// the predicted impact is much closer to where the rounds go
			// A minimum burst can use all that is left on a later pass. Wait for a
			// closer first sample, then keep the configured continuation window.
			if (m_bPointGun && m_bGunAimed && !m_bFiredThisPass)
				radius = Math.Min(radius, 25);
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
			else if (inWindow && !m_bReleased && GroupReady(run, m_iWeaponGroup, m_sStorePrefab))
			{
				Trigger(run, true);
				m_bPressed = true;
				m_bReleased = true;
			}
		}
		return false;
	}

	void ~R3D_AirAction_Attack()
	{
		UnwatchBurst();
		if (R3D_StoresFire.s_OnStoreLaunched)
			R3D_StoresFire.s_OnStoreLaunched.Remove(OnMissileLaunched);
	}

	protected bool CanFlyPass(R3D_AirMissionRun run)
	{
		if (!m_bRadio && m_eTarget == R3D_EAirAttackTarget.ENEMY_BUILDING)
			return false;
		if (m_bRadio && !RadioTargetValid(run))
		{
			run.Log("Attack: no matching target, leaving the area");
			return false;
		}
		m_bPrimaryLoaded = GroupLoaded(run, m_iWeaponGroup, m_eWeapon == R3D_EAirAttackWeapon.TRIGGER_HELD, m_sStorePrefab);
		if (m_bPrimaryLoaded || MissileTarget(run))
			return true;
		if (m_bRadio)
			run.Log("Attack: no usable ammunition, leaving the area");
		else
			run.Fail(string.Format("Attack: no matching ammunition in weapon group %1", m_iWeaponGroup));
		return false;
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
