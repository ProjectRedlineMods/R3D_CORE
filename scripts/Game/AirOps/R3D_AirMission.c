// Arma Reforger (Enfusion) - R3D air missions: a route of waypoints with actions, placed in a world (World Editor)
// or saved as a prefab template, flown by an AI crew on R3D_AutopilotComponent. The Workbench side (drawing,
// validation, preview, the R3D Air Mission tool) is in this file under #ifdef WORKBENCH and in
// scripts/WorkbenchGame/AirOps/R3D_AirMissionTool.c. Design: docs/AIR_MISSIONS.md.

//! What a waypoint's altitude is measured from
enum R3D_EAirAltRef
{
	AGL,	//!< above the ground under the point
	ASL		//!< above sea level
}

//! When a mission starts by itself
enum R3D_EAirMissionStart
{
	GAME_START,	//!< when the world starts (after the start delay)
	MANUAL		//!< only when something calls R3D_AirMissionEntity.StartMission (Scenario Framework, a trigger, a script)
}

//------------------------------------------------------------------------------------------------
//! One step a mission does at a waypoint. Begin runs once; Update is called every tick until it returns true.
//! Subclasses are picked from a dropdown in the waypoint's action list (BaseContainerProps).
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction
{
	//! Drops something that is meant for the waypoint's place
	bool IsDrop()
	{
		return false;
	}

	[Attribute("", UIWidgets.EditBox, "Note shown in the editor")]
	string m_sNote;

	void Begin(R3D_AirMissionRun run);

	bool Update(R3D_AirMissionRun run)
	{
		return true;
	}

	//! The flight ended while this action was running (aircraft lost, time limit, removed): let go of anything held.
	//! The aircraft may already be gone.
	void Stop(R3D_AirMissionRun run);

	//! Short text for the waypoint label in the World Editor
	string Describe()
	{
		return ClassName().Substring(14, ClassName().Length() - 14);	// after "R3D_AirAction_"
	}

	//! Validation of this action at its waypoint (Workbench): problems are added to the list
	void Check(R3D_AirMissionEntity mission, int index, notnull array<string> problems);

	//! The drop run, attack run and the like: the leg into this waypoint should be straight and long enough
	float WantsStraightRun()
	{
		return 0;
	}
}

//! Fly the following legs at this speed (until another speed is set or a waypoint sets its own)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_SetSpeed : R3D_AirAction
{
	[Attribute("300", UIWidgets.EditBox, "Speed, km/h")]
	float m_fKmh;

	override void Begin(R3D_AirMissionRun run)
	{
		run.m_fSpeedKmh = m_fKmh;
		if (run.GetAutopilot())
			run.GetAutopilot().SetTargets(run.GetAutopilot().GetWantedAltitude(), m_fKmh);
	}

	override string Describe()
	{
		return string.Format("Speed %1", Math.Round(m_fKmh));
	}
}

//! Flap lever (0 up, 1 full)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_SetFlaps : R3D_AirAction
{
	[Attribute("0.5", UIWidgets.Slider, "Flap lever: 0 up, 1 full", "0 1 0.05")]
	float m_fLever;

	override void Begin(R3D_AirMissionRun run)
	{
		if (run.GetMission().m_Planned)
			run.m_bDropPrepared = m_fLever > 0;
		if (run.GetInput())
			run.GetInput().SetPilotFlaps(m_fLever);
	}

	override string Describe()
	{
		return string.Format("Flaps %1", m_fLever);
	}
}

//! Cargo ramp to a state of its R3D_ToggleAircraftRampAction (open or closed state of the aircraft's catalog entry
//! when the name is empty); waits while it moves
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_SetRamp : R3D_AirAction
{
	[Attribute("1", UIWidgets.CheckBox, "Open (else closed)")]
	bool m_bOpen;

	[Attribute("", UIWidgets.EditBox, "Ramp state name (R3D_RampState Name); empty: the aircraft's open / closed state")]
	string m_sState;

	protected float m_fDoneAt;

	override void Begin(R3D_AirMissionRun run)
	{
		string state = m_sState;
		if (state.IsEmpty())
		{
			if (m_bOpen)
				state = run.GetDef().OpenState(!run.OnGround());
			else
				state = run.GetDef().m_sRampClosedState;
		}
		R3D_ToggleAircraftRampAction ramp = run.GetRamp();
		if (ramp)
			ramp.SetStateByName(state);
		m_fDoneAt = run.Now() + run.GetDef().m_fRampSeconds;
	}

	override bool Update(R3D_AirMissionRun run)
	{
		return run.Now() >= m_fDoneAt;
	}

	override string Describe()
	{
		if (m_bOpen)
			return "Ramp open";
		return "Ramp closed";
	}
}

//! Parked: engines off, or on again (waits until they idle)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Engines : R3D_AirAction
{
	[Attribute("0", UIWidgets.CheckBox, "On (else off)")]
	bool m_bOn;

	protected static const float START_TIME = 240;	// longest spool-up it waits for, seconds (some turboprops need 120)
	protected float m_fGiveUp;
	protected float m_fReadyAt;	// not done before this: the aircraft's own start time (its start sound runs that long)

	override void Begin(R3D_AirMissionRun run)
	{
		m_fGiveUp = run.Now() + START_TIME;
		m_fReadyAt = 0;
		ADM_AirplaneControllerComponent c = GetController(run);
		if (!c || !run.OnGround())
		{
			run.Fail("Engines: not on the ground");
			m_fGiveUp = 0;
			return;
		}
		if (!m_bOn)
		{
			c.StopEngines();
			return;
		}
		if (!c.IsAnyEngineOn() && run.GetAutopilot())
			m_fReadyAt = run.Now() + run.GetAutopilot().GetEngineStartTime();
		c.StartEngines();
		if (!c.IsAnyEngineOn())
		{
			run.Fail("Engines: none starts (no fuel, or failed)");
			m_fGiveUp = 0;
			m_fReadyAt = 0;
		}
	}

	override bool Update(R3D_AirMissionRun run)
	{
		ADM_AirplaneControllerComponent c = GetController(run);
		if (!c || !m_bOn || (c.AreEnginesAtIdle() && run.Now() >= m_fReadyAt))
			return true;
		if (run.Now() < m_fGiveUp)
			return false;
		if (m_fGiveUp > 0)
			run.Fail("Engines: not running after the start time");
		return true;
	}

	protected ADM_AirplaneControllerComponent GetController(R3D_AirMissionRun run)
	{
		if (!run.GetAircraft())
			return null;
		return ADM_AirplaneControllerComponent.Cast(run.GetAircraft().FindComponent(ADM_AirplaneControllerComponent));
	}

	override string Describe()
	{
		if (m_bOn)
			return "Engines on";
		return "Engines off";
	}
}

//! Circle the waypoint for a time
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Orbit : R3D_AirAction
{
	[Attribute("120", UIWidgets.EditBox, "Seconds")]
	float m_fSeconds;

	[Attribute("0", UIWidgets.EditBox, "Radius, metres (0: twice the turning radius at the speed)")]
	float m_fRadius;

	[Attribute("0", UIWidgets.CheckBox, "Turn right (clockwise seen from above)")]
	bool m_bRight;

	protected float m_fDoneAt;

	override void Begin(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		if (!ap)
			return;
		float r = m_fRadius;
		if (r <= 0)
			r = 2 * ap.TurnRadius(run.m_fSpeedKmh);
		vector p = run.GetWaypointPos(run.GetIndex());
		ap.EngageOrbit(p, r, m_bRight, p[1], run.m_fSpeedKmh);
		m_fDoneAt = run.Now() + m_fSeconds;
	}

	override bool Update(R3D_AirMissionRun run)
	{
		return run.Now() >= m_fDoneAt;
	}

	override string Describe()
	{
		return string.Format("Orbit %1 s", Math.Round(m_fSeconds));
	}
}

//! Hold the present heading and altitude for a time
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Wait : R3D_AirAction
{
	[Attribute("30", UIWidgets.EditBox, "Seconds")]
	float m_fSeconds;

	protected float m_fDoneAt;

	override void Begin(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		IEntity a = run.GetAircraft();
		if (ap && a && !run.OnGround())
			ap.EngageHold(a.GetYawPitchRoll()[0], ap.GetWantedAltitude(), run.m_fSpeedKmh);
		m_fDoneAt = run.Now() + m_fSeconds;
	}

	override bool Update(R3D_AirMissionRun run)
	{
		return run.Now() >= m_fDoneAt;
	}

	override string Describe()
	{
		return string.Format("Wait %1 s", Math.Round(m_fSeconds));
	}
}

//! Jump light (R3D_ParatroopDropComponent): GREEN starts the stick of whoever is aboard as passengers
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_JumpLight : R3D_AirAction
{
	[Attribute("1", UIWidgets.ComboBox, "Light", "", ParamEnumArray.FromEnum(R3D_EJumpLight))]
	R3D_EJumpLight m_eLight;

	//! Green sends the stick
	override bool IsDrop()
	{
		return m_eLight == R3D_EJumpLight.GREEN;
	}

	override void Begin(R3D_AirMissionRun run)
	{
		if (run.GetDrop())
			run.GetDrop().SetJumpLight(m_eLight);
	}

	override string Describe()
	{
		return "Light " + typename.EnumToString(R3D_EJumpLight, m_eLight);
	}
}

//! Release the cargo in the hold (R3D_AircraftCargoComponent) on its parachutes
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_DropCargo : R3D_AirAction
{
	override bool IsDrop()
	{
		return true;
	}

	override void Begin(R3D_AirMissionRun run)
	{
		string why;
		if (run.GetDrop())
			why = run.GetDrop().WhyNoAirdrop();
		if (!why.IsEmpty())
		{
			run.Fail("cargo not dropped: " + why);
			return;
		}
		if (run.GetDrop())
			run.m_Dropped = run.GetDrop().DropCargo();
		run.Log(string.Format("cargo on its way out: %1", run.m_Dropped));
	}

	//! Done once the load has left the aircraft
	override bool Update(R3D_AirMissionRun run)
	{
		R3D_ParatroopDropComponent drop = run.GetDrop();
		if (drop && drop.IsCargoLeaving())
			return false;
		if (drop && run.m_Dropped && drop.LoadedCargo() == run.m_Dropped)
		{
			run.m_Dropped = null;
			run.Fail("cargo not dropped: stopped on its way out");
		}
		return true;
	}

	override float WantsStraightRun()
	{
		return 2000;
	}

	override string Describe()
	{
		return "Drop cargo";
	}
}

//! Every passenger jumps (the stick goes on the green light); done when the last is out (or some time after that is due)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Paradrop : R3D_AirAction
{
	override bool IsDrop()
	{
		return true;
	}

	protected float m_fBegan;
	protected float m_fGiveUp;

	override void Begin(R3D_AirMissionRun run)
	{
		m_fBegan = run.Now();
		m_fGiveUp = m_fBegan + 30;
		if (!run.GetDrop())
			return;
		run.GetDrop().SetJumpLight(R3D_EJumpLight.GREEN);
		m_fGiveUp += run.GetDrop().StickTime();
	}

	override bool Update(R3D_AirMissionRun run)
	{
		R3D_ParatroopDropComponent drop = run.GetDrop();
		if (!drop)
			return true;
		if (run.Now() - m_fBegan < 2 || (drop.IsDropping() && run.Now() < m_fGiveUp))
			return false;
		drop.SetJumpLight(R3D_EJumpLight.OFF);
		return true;
	}

	override float WantsStraightRun()
	{
		return 2000;
	}

	override string Describe()
	{
		return "Paradrop";
	}
}

//! Land on an airfield's runway (R3D_Airfields) and stop on it
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Land : R3D_AirAction
{
	[Attribute("Arland", UIWidgets.EditBox, "Airfield name")]
	string m_sAirfield;

	[Attribute("", UIWidgets.EditBox, "Runway name (empty: the first)")]
	string m_sRunway;

	[Attribute("900", UIWidgets.EditBox, "Give up (and go on with the mission) after this many seconds")]
	float m_fTimeout;

	protected R3D_AirfieldRunway m_Runway;
	protected int m_iTries;

	protected float m_fGiveUp;
	protected bool m_bTaxiQueued;

	override void Begin(R3D_AirMissionRun run)
	{
		m_fGiveUp = run.Now() + m_fTimeout;
		m_bTaxiQueued = false;
		R3D_AirfieldRunway r = R3D_AirMissionEntity.FindRunway(m_sAirfield, m_sRunway);
		if (!r || !run.GetAutopilot())
		{
			run.Fail("no runway " + m_sAirfield + " " + m_sRunway);
			m_fGiveUp = 0;
			return;
		}
		m_Runway = r;
		m_iTries = 0;
		Engage(run);
	}

	//! The landing, with a taxi that is the mission's next action queued behind it: the aircraft rolls on off the runway
	//! instead of stopping on it first
	protected void Engage(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		ap.EngageLandingRunway(m_Runway);
		m_bTaxiQueued = false;
		R3D_AirAction_Taxi taxi = R3D_AirAction_Taxi.Cast(run.GetNextAction());
		if (!taxi || taxi.m_sAirfield != m_sAirfield || ap.GetMode() != R3D_EAutopilotMode.LAND)
			return;
		R3D_AirfieldData af = R3D_AirMissionEntity.FindAirfield(m_sAirfield);
		if (!af || af.FindNode(taxi.GetNode(af)) < 0)
			return;
		ap.SetTaxiAfterLanding(af, taxi.GetNode(af));
		m_bTaxiQueued = true;
	}

	override bool Update(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		if (!ap)
			return true;
		if (m_bTaxiQueued && ap.GetMode() == R3D_EAutopilotMode.TAXI)
		{
			run.m_bTaxiFromLanding = true;	// for the taxi action, next: it is under way
			return true;
		}
		if (run.Now() > m_fGiveUp)
		{
			ap.SetTaxiAfterLanding(null, "");
			if (m_fGiveUp > 0)
				run.Fail("Land: not down after " + m_fTimeout + " s");
			run.m_bAirborneAfterFail = !run.OnGround();
			return true;
		}
		if (ap.GetMode() == R3D_EAutopilotMode.LAND)
			return ap.GetLandPhase() == R3D_ELandPhase.STOPPED;
		if (run.OnGround())
			return true;	// the autopilot lets go once stopped on the runway
		// in the air and not landing: the landing was called off (runway blocked, too heavy, missed twice)
		if (m_iTries < 2)
		{
			m_iTries++;
			run.Log("landing called off, trying again");
			Engage(run);
			return false;
		}
		run.Fail("Land: called off on " + m_sAirfield + " " + m_sRunway);
		run.m_bAirborneAfterFail = true;	// what follows at this airfield is off
		return true;
	}

	override void Check(R3D_AirMissionEntity mission, int index, notnull array<string> problems)
	{
		R3D_AirfieldRunway r = R3D_AirMissionEntity.FindRunway(m_sAirfield, m_sRunway);
		if (!r)
		{
			problems.Insert(string.Format("WP %1: Land: no runway '%2' at airfield '%3' (in this world)", index, m_sRunway, m_sAirfield));
			return;
		}
		vector from = mission.GetWaypointWorld(index);
		vector to = r.GetThreshold(null);
		vector leg = to - from;
		leg[1] = 0;
		float off = Math.AbsFloat(SCR_Math.DeltaAngle(leg.ToYaw(), r.GetDir().ToYaw()));
		if (off > 60)
			problems.Insert(string.Format("WP %1: Land: the waypoint is %3 deg off runway %2's approach line (the autopilot flies a pattern onto final; put it out on the extended centreline for a straight-in)", index, r.m_sName, Math.Round(off)));
	}

	override string Describe()
	{
		return "Land " + m_sAirfield + " " + m_sRunway;
	}
}

//! On the ground: taxi to an airfield taxi node (R3D_AirfieldTaxiNode name, e.g. the dump or parking)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Taxi : R3D_AirAction
{
	[Attribute("Arland", UIWidgets.EditBox, "Airfield name")]
	string m_sAirfield;

	[Attribute("", UIWidgets.EditBox, "Taxi node or airfield spot name (e.g. Supply dump)")]
	string m_sNode;

	protected float m_fGiveUp;
	protected float m_fBegun;

	//! The taxi node it goes to (m_sNode may be a spot's name: the supply dump, a parking place)
	string GetNode(notnull R3D_AirfieldData af)
	{
		if (af.FindNode(m_sNode) < 0 && af.FindSpot(m_sNode))
			return af.FindSpot(m_sNode).m_sNode;
		return m_sNode;
	}

	override void Begin(R3D_AirMissionRun run)
	{
		m_fBegun = run.Now();
		m_fGiveUp = m_fBegun + 600;
		bool rolling = run.m_bTaxiFromLanding;
		run.m_bTaxiFromLanding = false;
		if (rolling && run.GetAutopilot() && run.GetAutopilot().GetMode() == R3D_EAutopilotMode.TAXI)
			return;	// the landing before it rolled straight on into this taxi
		R3D_AirfieldData af = R3D_AirMissionEntity.FindAirfield(m_sAirfield);
		string node = m_sNode;
		if (af)
			node = GetNode(af);
		if (!run.OnGround())
		{
			run.Fail("Taxi: not on the ground");
			m_fGiveUp = 0;	// flying: on along the route
			return;
		}
		if (!af || !run.GetAutopilot() || !run.GetAutopilot().EngageTaxiTo(af, node))
		{
			run.Fail("cannot taxi to " + m_sAirfield + " " + m_sNode);
			m_fGiveUp = 0;
			EndMission(run);
		}
	}

	override bool Update(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		if (!ap || m_fGiveUp <= 0)
			return true;	// could not begin: reported there
		if (run.Now() > m_fGiveUp)
		{
			run.Fail("Taxi: not at " + m_sAirfield + " " + m_sNode + " in time");
			if (ap.GetMode() == R3D_EAutopilotMode.TAXI)
			{
				ap.Disengage();
				if (run.GetInput())
				{
					// stopped where it is: the autopilot no longer holds the brakes
					run.GetInput().SetPilotThrust(0);
					run.GetInput().SetPilotSteer(0);
					run.GetInput().SetPilotBrakes(1, true);
				}
			}
			EndMission(run);
			return true;
		}
		if (run.Now() < m_fBegun + 2)
			return false;	// the remaining distance is filled in on the autopilot's next frames
		if (ap.IsTurningBackOnRunway())
			return false;	// the turn at the runway's end: the taxi itself comes after it
		if (ap.GetMode() != R3D_EAutopilotMode.TAXI)
		{
			// the autopilot also lets go when it finds no way on: only at the node is it done
			R3D_AirfieldData af = R3D_AirMissionEntity.FindAirfield(m_sAirfield);
			int node = -1;
			if (af)
				node = af.FindNode(GetNode(af));
			if (node >= 0 && run.GetAircraft() && vector.DistanceXZ(run.GetAircraft().GetOrigin(), af.GetNodePosition(GetNode(af))) > R3D_AutopilotComponent.TAXI_REACH + 20)
			{
				run.Fail("Taxi: stopped short of " + m_sAirfield + " " + m_sNode);
				EndMission(run);
			}
			return true;
		}
		// still taxiing: the autopilot hands back once it has stopped at the node (on a server whose client flies the
		// aircraft, when that client reports it)
		return false;
	}

	//! What comes after a taxi (ramp, cargo, takeoff) belongs to the place it did not reach
	protected void EndMission(R3D_AirMissionRun run)
	{
		run.Finish("taxi failed", run.GetMission().m_bDespawnAtEnd);
	}

	override string Describe()
	{
		return "Taxi " + m_sNode;
	}
}

//! Take off from an airfield's runway (from the ground; climbs out and holds the runway heading)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Takeoff : R3D_AirAction
{
	[Attribute("Arland", UIWidgets.EditBox, "Airfield name")]
	string m_sAirfield;

	[Attribute("", UIWidgets.EditBox, "Runway name (empty: the direction whose takeoff point is the shortest taxi away)")]
	string m_sRunway;

	protected float m_fGiveUp;
	protected float m_fBegun;

	override void Begin(R3D_AirMissionRun run)
	{
		m_fGiveUp = run.Now() + 600;
		m_fBegun = run.Now();
		if (!run.OnGround())
		{
			m_fGiveUp = 0;	// still flying (a landing was called off): nothing to take off from
			return;
		}
		R3D_AirfieldRunway r;
		if (m_sRunway.IsEmpty() && run.GetAutopilot() && run.GetAircraft())
		{
			R3D_AirfieldData field = R3D_AirMissionEntity.FindAirfield(m_sAirfield);
			if (field)
				r = field.FindTakeoffRunway(run.GetAircraft().GetOrigin(), run.GetAircraft().GetTransformAxis(2), run.GetAutopilot().GetSpan());
			if (r)
				run.Log("nearest takeoff point: runway " + r.m_sName);
		}
		if (!r)
			r = R3D_AirMissionEntity.FindRunway(m_sAirfield, m_sRunway, false);
		if (!r || !run.GetAutopilot())
		{
			run.Fail("no runway " + m_sAirfield + " " + m_sRunway);
			m_fGiveUp = 0;
			return;
		}
		// not on the runway yet: taxi to its line-up spot first and turn onto it from there
		R3D_AirfieldData af = R3D_AirMissionEntity.FindAirfield(m_sAirfield);
		R3D_AirfieldSpot hold;
		if (af)
			hold = af.FindSpotOfType(R3D_EAirfieldSpot.RUNWAY_HOLD, r.m_sName);
		IEntity a = run.GetAircraft();
		bool onRunway = a && r.Contains(a.GetOrigin()) && vector.DistanceXZ(a.GetOrigin(), r.GetThreshold(null)) < 150;
		if (!onRunway && hold && run.GetAutopilot().EngageTaxiTo(af, hold.m_sNode))
		{
			run.GetAutopilot().SetTakeoffAfterTaxi(r);
			run.Log("taxi to " + hold.m_sNode + ", then take off from " + r.m_sName);
			return;
		}
		if (!a || !r.Contains(a.GetOrigin()))
		{
			run.Fail("Takeoff: no taxi way to runway " + m_sAirfield + " " + r.m_sName);
			run.Finish("no way to the runway", true);
			m_fGiveUp = 0;
			return;
		}
		run.GetAutopilot().EngageTakeoffRunway(r);
	}

	override bool Update(R3D_AirMissionRun run)
	{
		R3D_AutopilotComponent ap = run.GetAutopilot();
		if (!ap || m_fGiveUp <= 0)
			return true;	// could not begin, or was flying already
		if (ap.GetMode() == R3D_EAutopilotMode.HOLD)
			return true;
		if (run.Now() > m_fGiveUp && run.IsParked())
		{
			run.Fail("Takeoff: not off the ground in time on " + m_sAirfield + " " + m_sRunway);
			run.Finish("no takeoff", true);
			return true;
		}
		// rolling or climbing out by then: two minutes more to get to height
		if (run.Now() > m_fGiveUp + 120)
		{
			run.Fail("Takeoff: not at height in time from " + m_sAirfield + " " + m_sRunway);
			if (run.OnGround())
				run.Finish("no takeoff", true);
			return true;
		}
		if (ap.GetMode() == R3D_EAutopilotMode.OFF && run.Now() > m_fBegun + 3 && run.OnGround())
		{
			run.Fail("Takeoff: rejected on " + m_sAirfield + " " + m_sRunway);
			run.Finish("takeoff rejected", true);
			return true;
		}
		return false;
	}

	override void Check(R3D_AirMissionEntity mission, int index, notnull array<string> problems)
	{
		if (!R3D_AirMissionEntity.FindRunway(m_sAirfield, m_sRunway, false))
			problems.Insert(string.Format("WP %1: Takeoff: no runway '%2' at airfield '%3' (in this world)", index, m_sRunway, m_sAirfield));
	}

	override string Describe()
	{
		return "Takeoff " + m_sAirfield + " " + m_sRunway;
	}
}

//! A message to every player of a faction
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Notify : R3D_AirAction
{
	[Attribute("", UIWidgets.EditBox, "Faction key (empty: the mission's faction)")]
	string m_sFaction;

	[Attribute("", UIWidgets.EditBox, "Text")]
	string m_sText;

	override void Begin(R3D_AirMissionRun run)
	{
		string key = m_sFaction;
		if (key.IsEmpty())
			key = run.GetMission().GetSide();
		run.Log("notify " + key + ": " + m_sText);
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int id : players)
		{
			Faction f = SCR_FactionManager.SGetPlayerFaction(id);
			if (f && f.GetFactionKey() == key)
				R3D_AirResupplySystem.NotifyPlayer(id, m_sText);
		}
	}

	override string Describe()
	{
		return "Notify";
	}
}

//! The aircraft and its crew are removed; the mission ends
[BaseContainerProps(), BaseContainerCustomTitleField("m_sNote")]
class R3D_AirAction_Despawn : R3D_AirAction
{
	override void Begin(R3D_AirMissionRun run)
	{
		run.Finish("despawned", true);
	}

	override string Describe()
	{
		return "Despawn";
	}
}

//------------------------------------------------------------------------------------------------
//! A point on the route. The position is relative to the mission entity (moved with it; a gizmo per point in the
//! World Editor); its y is not used: the altitude is m_fAltitude above the ground (AGL) or above sea level (ASL).
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_AirWaypoint
{
	[Attribute("", UIWidgets.EditBox, "Name (labels and the log)")]
	string m_sName;

	[Attribute("0 0 0", params: "inf inf purpose=coords space=entity", desc: "Position relative to the mission entity (y not used)")]
	vector m_vPosition;

	[Attribute("300", UIWidgets.EditBox, "Altitude, metres")]
	float m_fAltitude;

	[Attribute("0", UIWidgets.ComboBox, "Altitude measured from", "", ParamEnumArray.FromEnum(R3D_EAirAltRef))]
	R3D_EAirAltRef m_eAltRef;

	[Attribute("0", UIWidgets.EditBox, "Speed on the leg to this point, km/h (0: the mission's speed now)")]
	float m_fSpeedKmh;

	[Attribute(desc: "Done in order on arrival")]
	ref array<ref R3D_AirAction> m_aActions;
}

//------------------------------------------------------------------------------------------------
class R3D_AirMissionEntityClass : GenericEntityClass
{
}

//! An air mission: aircraft, crew, cargo and a route. Starts by itself at the game start or when StartMission is
//! called (server); spawns the aircraft at the first waypoint and flies the route, doing each waypoint's actions.
class R3D_AirMissionEntity : GenericEntity
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Aircraft prefab (needs R3D_AutopilotComponent), from an aircraft mod", "et", category: "Aircraft")]
	ResourceName m_sAircraft;

	[Attribute("", UIWidgets.EditBox, "Faction key (who may call it in, messages, whom it attacks for); empty: its crew's", category: "Aircraft")]
	string m_sFaction;
	protected string m_sCrewFaction;	// of the crew last seated

	void SetCrewFaction(string key)
	{
		m_sCrewFaction = key;
	}

	//! The side it flies for: the one set, else its crew's
	string GetSide()
	{
		if (!m_sFaction.IsEmpty())
			return m_sFaction;
		if (!m_sCrewFaction.IsEmpty())
			return m_sCrewFaction;
		return CrewPrefabSide();
	}

	//! The character that will fly it: the mission's own, else its aircraft's
	protected ResourceName CrewPrefab()
	{
		R3D_AirResupplyAircraft def = R3D_AirResupplyCatalog.FindForPrefab(m_sAircraft);
		if (m_sCrewPrefab.IsEmpty() && def)
			return def.m_sCrewPrefab;
		return m_sCrewPrefab;
	}

	//! Before a crew is on board: the side its character prefab is on ("" when there is no crew)
	protected string CrewPrefabSide()
	{
		ResourceName crew = CrewPrefab();
		string key;
		Resource res;
		if (!crew.IsEmpty())
			res = Resource.Load(crew);
		if (!res || !res.IsValid())
			return key;
		IEntityComponentSource src = SCR_BaseContainerTools.FindComponentSource(res, FactionAffiliationComponent);
		if (src)
			src.Get("faction affiliation", key);
		return key;
	}

	[Attribute("", UIWidgets.ResourceNamePicker, "Crew character (empty: the aircraft's air resupply catalog entry)", "et", category: "Aircraft")]
	ResourceName m_sCrewPrefab;

	//! Set by script before the start: the crew takes m_sFaction's side, whatever its prefab says
	bool m_bCrewJoinsFaction;

	//! Set by script before the start: an aircraft that already stands (or flies) in the world is flown, instead of a new one
	IEntity m_UseAircraft;

	R3D_PlannedFlight m_Planned;

	//! A planned flight can change routes. The same people stay aboard across runs.
	ref array<IEntity> m_FlightCrew;
	ref array<IEntity> m_FlightTroops;

	//! Set by script before the start: aircraft and crew stay when the flight is over, however it ended
	bool m_bHotStart;	// m_UseAircraft has just been spawned in the air: it starts flying at the mission's speed
	bool m_bKeepAircraft;

	[Attribute("", UIWidgets.ResourceNamePicker, "Cargo loaded in the hold at the start (e.g. an airdrop pallet; empty: none)", "et", category: "Aircraft")]
	ResourceName m_sCargoPrefab;

	[Attribute("", UIWidgets.ResourceNamePicker, "Paratroopers: a group prefab whose members sit in the cargo seats at the start (empty: none)", "et", category: "Aircraft")]
	ResourceName m_sTroopGroup;

	[Attribute("8", UIWidgets.EditBox, "Paratroopers: at most this many", category: "Aircraft")]
	int m_iTroops;

	[Attribute("300", UIWidgets.EditBox, "Speed, km/h, until a waypoint or action sets another", category: "Flight")]
	float m_fSpeedKmh;

	[Attribute("0", UIWidgets.CheckBox, "Start on the ground at the first waypoint, engines off (for a Takeoff action there); else in the air at its altitude and speed", category: "Flight")]
	bool m_bStartOnGround;

	[Attribute("1", UIWidgets.CheckBox, "Remove the aircraft after the last waypoint", category: "Flight")]
	bool m_bDespawnAtEnd;

	[Attribute("0", UIWidgets.ComboBox, "Starts", "", ParamEnumArray.FromEnum(R3D_EAirMissionStart), category: "Start")]
	R3D_EAirMissionStart m_eStart;

	[Attribute("5", UIWidgets.EditBox, "Seconds after the world starts (GAME_START)", category: "Start")]
	float m_fStartDelay;

	[Attribute("3600", UIWidgets.EditBox, "Hard limit: the aircraft is removed this many seconds after the start", category: "Start")]
	float m_fMaxSeconds;

	[Attribute("400", UIWidgets.EditBox, "Cargo and paratroopers are only dropped this close beside their waypoint, metres (0: anywhere): further off, it flies round for another run, twice at most", category: "Flight")]
	float m_fDropOffset;

	[Attribute("60", UIWidgets.EditBox, "Players calling it in (RequestMission): seconds from one start to the next", category: "Player requests")]
	float m_fRequestWait;

	[Attribute("0", UIWidgets.EditBox, "Players calling it in: how often in all; 0: no limit", category: "Player requests")]
	int m_iRequestLimit;

	[Attribute("-1", UIWidgets.ComboBox, "Players calling it in: lowest rank; INVALID: any", enums: ParamEnumArray.FromEnum(SCR_ECharacterRank), category: "Player requests")]
	SCR_ECharacterRank m_iRequestMinRank;

	[Attribute("60", UIWidgets.EditBox, "Validation: least height above the ground on a leg, metres", category: "Validation")]
	float m_fMinClearance;

	[Attribute("30", UIWidgets.EditBox, "Validation: bank angle the turns are flown at, degrees", category: "Validation")]
	float m_fBankDeg;

	[Attribute("10", UIWidgets.EditBox, "Validation: steepest climb, percent", category: "Validation")]
	float m_fMaxClimbPct;

	[Attribute(desc: "The route", category: "Route")]
	ref array<ref R3D_AirWaypoint> m_aWaypoints;

	protected ref R3D_AirMissionRun m_Run;

	protected bool m_bPlaced;	// from a world or prefab source (not spawned bare by a script)

	void R3D_AirMissionEntity(IEntitySource src, IEntity parent)
	{
		m_bPlaced = src != null;
		SetEventMask(EntityEvent.INIT);
	}

	override void EOnInit(IEntity owner)
	{
		if (!m_bPlaced || !GetGame().InPlayMode() || !Replication.IsServer())
			return;
		if (m_eStart == R3D_EAirMissionStart.GAME_START)
			GetGame().GetCallqueue().CallLater(StartAuto, Math.Max(m_fStartDelay, 0.1) * 1000);
	}

	void ~R3D_AirMissionEntity()
	{
		if (m_Run && !m_Run.IsOver())
			m_Run.Finish("the mission entity was removed", true);
	}

	protected void StartAuto()
	{
		string why = StartMission();
		if (!why.IsEmpty())
			Print("R3D_AirMission " + GetName() + ": not started: " + why, LogLevel.WARNING);
	}

	//! Server: start the mission (once at a time). "" when started, else why not.
	//! Pass the requesting player's server-resolved ID for CAS credit. Automatic flights have no caller.
	string StartMission(int callerPlayerId = 0)
	{
		if (!Replication.IsServer())
			return "Only the server starts air missions";
		if (m_Run && !m_Run.IsOver())
			return "Already flying";
		if (!m_aWaypoints || m_aWaypoints.IsEmpty())
			return "No waypoints";
		m_Run = new R3D_AirMissionRun();
		string why = m_Run.Start(this, callerPlayerId);
		if (!why.IsEmpty())
		{
			m_Run.Finish(why, true);
			m_Run = null;
		}
		return why;
	}

	protected int m_iRequests;		// started for players so far
	protected float m_fRequestAt;	// world time (s) of the last one

	//! For a radio or user action, resolve the actual requester on the server before the flight starts.
	string RequestMission(IEntity user)
	{
		if (!Replication.IsServer() || !user)
			return "No requesting player";
		int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(user);
		if (id <= 0)
			return "No requesting player";
		Faction faction = SCR_FactionManager.SGetFaction(user);
		// the crew that will fly it, not the last flight's
		string side = m_sFaction;
		if (side.IsEmpty())
			side = CrewPrefabSide();
		if (side.IsEmpty() && !CrewPrefab().IsEmpty())
			return "This mission's crew has no side";
		if (!side.IsEmpty() && (!faction || faction.GetFactionKey() != side))
			return "This mission belongs to another faction";
		if (!R3D_CrewAccess.IsFit(user))
			return "You must be alive and awake to call it in";
		if (m_iRequestMinRank >= 0 && m_iRequestMinRank != SCR_ECharacterRank.INVALID && !R3D_VF17PanelComponent.RankAllows(user, m_iRequestMinRank))
			return string.Format("Only %1 and above can call it in", R3D_AirResupplySystem.RankName(m_iRequestMinRank));
		if (m_iRequestLimit > 0 && m_iRequests >= m_iRequestLimit)
			return "Not available any more";
		if (m_Run && !m_Run.IsOver())
			return "Already flying";
		float now = GetWorld().GetWorldTime() * 0.001;
		if (m_iRequests > 0 && now < m_fRequestAt + m_fRequestWait)
			return "Next one available in " + R3D_AirResupplySystem.FormatTime(m_fRequestAt + m_fRequestWait - now);
		string why = StartMission(id);
		if (why.IsEmpty())
		{
			m_iRequests++;
			m_fRequestAt = now;
		}
		return why;
	}

	R3D_AirMissionRun GetRun()
	{
		return m_Run;
	}

	int CountWaypoints()
	{
		if (!m_aWaypoints)
			return 0;
		return m_aWaypoints.Count();
	}

	R3D_AirWaypoint GetWaypoint(int i)
	{
		return m_aWaypoints[i];
	}

	//! A waypoint's world position, y = its altitude above sea level
	vector GetWaypointWorld(int i)
	{
		R3D_AirWaypoint wp = m_aWaypoints[i];
		vector p = CoordToParent(Vector(wp.m_vPosition[0], 0, wp.m_vPosition[2]));
		if (wp.m_eAltRef == R3D_EAirAltRef.ASL)
			p[1] = wp.m_fAltitude;
		else
			p[1] = Math.Max(GetWorld().GetSurfaceY(p[0], p[2]), 0) + wp.m_fAltitude;
		return p;
	}

	//! Speed on the leg to waypoint i if the mission is at `current` before it (km/h)
	float LegSpeed(int i, float current)
	{
		if (m_aWaypoints[i].m_fSpeedKmh > 0)
			return m_aWaypoints[i].m_fSpeedKmh;
		return current;
	}

	//------------------------------------------------------------------------------------------------
	static R3D_AirfieldData FindAirfield(string name)
	{
		array<ref R3D_AirfieldData> all = R3D_Airfields.GetAll();
		if (!all)
			return null;
		foreach (R3D_AirfieldData af : all)
		{
			if (af.m_sName == name)
				return af;
		}
		return null;
	}

	//! With no name: the first that is for this use (landing or takeoff)
	static R3D_AirfieldRunway FindRunway(string airfield, string runway, bool landing = true)
	{
		R3D_AirfieldData af = FindAirfield(airfield);
		if (!af || !af.m_aRunways || af.m_aRunways.IsEmpty())
			return null;
		if (runway.IsEmpty())
		{
			foreach (R3D_AirfieldRunway any : af.m_aRunways)
			{
				if ((landing && any.m_bLanding) || (!landing && any.m_bTakeoff))
					return any;
			}
			return null;
		}
		foreach (R3D_AirfieldRunway r : af.m_aRunways)
		{
			if (r.m_sName == runway)
				return r;
		}
		return null;
	}

	//! Turning radius at a speed and bank (metres)
	static float TurnRadiusAt(float speedKmh, float bankDeg)
	{
		float v = speedKmh / 3.6;
		return v * v / (9.81 * Math.Tan(Math.Clamp(bankDeg, 5, 60) * Math.DEG2RAD));
	}

	//------------------------------------------------------------------------------------------------
	//! The route checked the way the editor shows it: terrain clearance along the legs, turns the aircraft can make
	//! at its speed and bank, climbs, and each action's own checks. One line per problem; badLegs[i] true when the
	//! leg into waypoint i has a problem.
	void Validate(notnull array<string> problems, array<bool> badLegs = null)
	{
		int n = CountWaypoints();
		if (badLegs)
		{
			badLegs.Clear();
			for (int b = 0; b < n; b++)
				badLegs.Insert(false);
		}
		if (n == 0)
		{
			problems.Insert("No waypoints");
			return;
		}
		float minClear = m_fMinClearance;
		float bank = m_fBankDeg;
		float maxClimb = m_fMaxClimbPct;
		if (bank <= 0)
			bank = 30;
		if (maxClimb <= 0)
			maxClimb = 10;
		BaseWorld world = GetWorld();
		float speed = m_fSpeedKmh;
		for (int i = 0; i < n; i++)
		{
			R3D_AirWaypoint wp = m_aWaypoints[i];
			float legSpeed = LegSpeed(i, speed);	// flown into this point and through the turn before it
			speed = legSpeed;
			if (wp.m_aActions)
			{
				foreach (R3D_AirAction act : wp.m_aActions)
				{
					if (!act)
						continue;
					act.Check(this, i, problems);
					if (R3D_AirAction_SetSpeed.Cast(act))
						speed = R3D_AirAction_SetSpeed.Cast(act).m_fKmh;	// from this point on
				}
			}
			if (i == 0)
				continue;
			vector a = GetWaypointWorld(i - 1);
			vector c = GetWaypointWorld(i);
			vector flat = c - a;
			flat[1] = 0;
			float len = flat.Length();
			bool bad;
			// terrain clearance (a leg from or to a point on the ground is a takeoff or landing leg: not checked)
			bool groundLeg = IsGroundPoint(i - 1) || IsGroundPoint(i);
			if (!groundLeg && len > 1)
			{
				float worst = 1e9;
				vector worstAt;
				float steps = Math.Max(2, Math.Ceil(len / 50));
				for (int s = 0; s <= steps; s++)
				{
					vector p = a + (c - a) * (s / steps);
					float clear = p[1] - Math.Max(world.GetSurfaceY(p[0], p[2]), 0);
					if (clear < worst)
					{
						worst = clear;
						worstAt = p;
					}
				}
				if (worst < minClear)
				{
					problems.Insert(string.Format("Leg %1-%2: %3 m above the ground at %4 (least %5 m)", i - 1, i, Math.Round(worst), Grid(worstAt), Math.Round(minClear)));
					bad = true;
				}
			}
			// climb / descent
			if (!groundLeg && len > 1)
			{
				float pct = (c[1] - a[1]) / len * 100;
				if (pct > maxClimb)
				{
					problems.Insert(string.Format("Leg %1-%2: climbs %3 %% (steepest %4 %%)", i - 1, i, Math.Round(pct), Math.Round(maxClimb)));
					bad = true;
				}
				else if (pct < -maxClimb * 1.5)
				{
					problems.Insert(string.Format("Leg %1-%2: descends %3 %%", i - 1, i, Math.Round(-pct)));
					bad = true;
				}
			}
			// the turn at the previous point: the turn starts this far before it, so both legs must be longer
			if (i >= 2)
			{
				vector inLeg = a - GetWaypointWorld(i - 2);
				inLeg[1] = 0;
				float turn = Math.AbsFloat(SCR_Math.DeltaAngle(inLeg.ToYaw(), flat.ToYaw()));
				float lead = TurnRadiusAt(legSpeed, bank) * Math.Tan(Math.Min(turn, 170) * 0.5 * Math.DEG2RAD);
				if (lead > Math.Min(inLeg.Length(), len))
				{
					problems.Insert(string.Format("WP %1: %2 deg turn at %3 km/h needs %4 m of leg (legs %5 m and %6 m)", i - 1, Math.Round(turn), Math.Round(legSpeed), Math.Round(lead), Math.Round(inLeg.Length()), Math.Round(len)));
					bad = true;
				}
			}
			// drop runs and the like want a straight leg in
			if (wp.m_aActions)
			{
				foreach (R3D_AirAction act2 : wp.m_aActions)
				{
					if (act2 && act2.WantsStraightRun() > len)
					{
						problems.Insert(string.Format("WP %1: %2 run-in is %3 m (wants %4 m straight)", i, act2.Describe(), Math.Round(len), Math.Round(act2.WantsStraightRun())));
						bad = true;
					}
				}
			}
			if (badLegs && bad)
				badLegs[i] = true;
		}
	}

	//! A point at or near the ground (takeoff, landing or taxi)
	//! Something is dropped there
	bool HasDrop(int i)
	{
		R3D_AirWaypoint wp = GetWaypoint(i);
		if (!wp || !wp.m_aActions)
			return false;
		foreach (R3D_AirAction a : wp.m_aActions)
		{
			if (a && a.IsDrop())
				return true;
		}
		return false;
	}

	bool IsGroundPoint(int i)
	{
		vector p = GetWaypointWorld(i);
		return p[1] - Math.Max(GetWorld().GetSurfaceY(p[0], p[2]), 0) < 20;
	}

	//! Seconds from the start to each waypoint, flying the legs straight at their speeds (the editor's ETA)
	void ComputeEtas(notnull array<float> etas)
	{
		etas.Clear();
		float t, speed = m_fSpeedKmh;
		for (int i = 0; i < CountWaypoints(); i++)
		{
			speed = LegSpeed(i, speed);
			if (i > 0)
			{
				vector d = GetWaypointWorld(i) - GetWaypointWorld(i - 1);
				t += d.Length() / Math.Max(speed / 3.6, 1);
			}
			etas.Insert(t);
			R3D_AirWaypoint wp = m_aWaypoints[i];
			if (!wp.m_aActions)
				continue;
			foreach (R3D_AirAction act : wp.m_aActions)
			{
				if (R3D_AirAction_SetSpeed.Cast(act))
					speed = R3D_AirAction_SetSpeed.Cast(act).m_fKmh;
				else if (R3D_AirAction_Orbit.Cast(act))
					t += R3D_AirAction_Orbit.Cast(act).m_fSeconds;
				else if (R3D_AirAction_Wait.Cast(act))
					t += R3D_AirAction_Wait.Cast(act).m_fSeconds;
			}
		}
	}

	static string Grid(vector p)
	{
		return string.Format("%1 %2", Math.Round(p[0]), Math.Round(p[2]));
	}

#ifdef WORKBENCH
	//------------------------------------------------------------------------------------------------
	// World Editor: the route drawn in the viewport, checked as it is edited, with a ghost aircraft preview
	protected bool m_bPreview;
	protected float m_fPreviewStart;
	protected float m_fPreviewRate = 4;
	protected ref array<string> m_aProblems = {};
	protected ref array<bool> m_aBadLegs = {};
	protected ref array<float> m_aEtas = {};
	protected bool m_bChecked;

	override int _WB_GetAfterWorldUpdateSpecs(IEntitySource src)
	{
		return EEntityFrameUpdateSpecs.CALL_WHEN_ENTITY_VISIBLE | EEntityFrameUpdateSpecs.CALL_WHEN_ENTITY_SELECTED;
	}

	override bool _WB_OnKeyChanged(BaseContainer src, string key, BaseContainerList ownerContainers, IEntity parent)
	{
		m_bChecked = false;
		return super._WB_OnKeyChanged(src, key, ownerContainers, parent);
	}

	//! Re-run the checks (after an edit; the tool calls it too)
	void Recheck(bool print = false)
	{
		m_aProblems.Clear();
		Validate(m_aProblems, m_aBadLegs);
		ComputeEtas(m_aEtas);
		m_bChecked = true;
		if (!print)
			return;
		if (m_aProblems.IsEmpty())
			Print(string.Format("R3D Air Mission %1: route OK, %2 waypoints, %3", GetName(), CountWaypoints(), FormatEta(LastEta())), LogLevel.NORMAL);
		foreach (string p : m_aProblems)
			Print("R3D Air Mission " + GetName() + ": " + p, LogLevel.WARNING);
	}

	float LastEta()
	{
		if (m_aEtas.IsEmpty())
			return 0;
		return m_aEtas[m_aEtas.Count() - 1];
	}

	static string FormatEta(float s)
	{
		int m = s / 60;
		int sec = s - m * 60;
		return string.Format("%1:%2", m, sec.ToString(2));
	}

	override void _WB_AfterWorldUpdate(float timeSlice)
	{
		super._WB_AfterWorldUpdate(timeSlice);
		int n = CountWaypoints();
		if (n == 0)
			return;
		if (!m_bChecked)
			Recheck();
		BaseWorld world = GetWorld();
		ShapeFlags flags = ShapeFlags.ONCE | ShapeFlags.NOZBUFFER | ShapeFlags.TRANSP;
		float speed = m_fSpeedKmh;
		for (int i = 0; i < n; i++)
		{
			vector p = GetWaypointWorld(i);
			vector ground = p;
			ground[1] = Math.Max(world.GetSurfaceY(p[0], p[2]), 0);
			R3D_AirWaypoint wp = m_aWaypoints[i];
			speed = LegSpeed(i, speed);
			// stalk to the ground, a disc on it, the point itself
			Line(0xAAFFFFFF, flags, ground, p);
			Shape.CreateCylinder(0x5533AAFF, flags, ground + "0 0.5 0", 25, 1);
			Shape.CreateSphere(0xFFFFCC00, flags, p, 6);
			if (i > 0)
			{
				vector a = GetWaypointWorld(i - 1);
				int col = 0xFF33DD55;
				if (i < m_aBadLegs.Count() && m_aBadLegs[i])
					col = 0xFFFF3333;
				Line(col, flags, a, p);
				vector mid = (a + p) * 0.5;
				vector dir = (p - a).Normalized();
				Shape.CreateArrow(mid - dir * 40, mid + dir * 40, 15, col, flags);
			}
			string label = string.Format("%1 %2\n%3 %4 m  %5 km/h", i, wp.m_sName, typename.EnumToString(R3D_EAirAltRef, wp.m_eAltRef), Math.Round(wp.m_fAltitude), Math.Round(speed));
			if (i < m_aEtas.Count())
				label += "  T+" + FormatEta(m_aEtas[i]);
			if (wp.m_aActions)
			{
				foreach (R3D_AirAction act : wp.m_aActions)
				{
					if (act)
						label += "\n" + act.Describe();
					if (R3D_AirAction_SetSpeed.Cast(act))
						speed = R3D_AirAction_SetSpeed.Cast(act).m_fKmh;
				}
			}
			DebugTextWorldSpace.Create(world, label, DebugTextFlags.ONCE | DebugTextFlags.CENTER | DebugTextFlags.FACE_CAMERA, p[0], p[1] + 25, p[2], 14, 0xFFFFFFFF, 0x80000000);
		}
		if (!m_aProblems.IsEmpty())
		{
			vector top = GetWaypointWorld(0) + "0 80 0";
			string all = string.Format("%1 problem(s):", m_aProblems.Count());
			foreach (string pr : m_aProblems)
				all += "\n" + pr;
			DebugTextWorldSpace.Create(world, all, DebugTextFlags.ONCE | DebugTextFlags.FACE_CAMERA, top[0], top[1], top[2], 13, 0xFFFF6666, 0xA0000000);
		}
		if (m_bPreview)
			DrawGhost(world, flags);
	}

	protected static void Line(int col, ShapeFlags flags, vector a, vector b)
	{
		vector pts[2];
		pts[0] = a;
		pts[1] = b;
		Shape.CreateLines(col, flags, pts, 2);
	}

	//! A ghost aircraft moving along the route at m_fPreviewRate times its speed (straight legs, no physics)
	protected void DrawGhost(BaseWorld world, ShapeFlags flags)
	{
		float t = (System.GetTickCount() - m_fPreviewStart) / 1000.0 * m_fPreviewRate;
		int n = m_aEtas.Count();
		if (n < 2 || t > m_aEtas[n - 1] + 5)
		{
			m_bPreview = false;
			return;
		}
		for (int i = 1; i < n; i++)
		{
			if (t > m_aEtas[i])
				continue;
			vector a = GetWaypointWorld(i - 1);
			vector b = GetWaypointWorld(i);
			float leg = m_aEtas[i] - m_aEtas[i - 1];
			vector p = b;
			if (leg > 0.01)
				p = a + (b - a) * Math.Clamp((t - m_aEtas[i - 1]) / leg, 0, 1);
			vector dir = (b - a).Normalized();
			Shape.CreateArrow(p - dir * 30, p + dir * 30, 25, 0xFF00FFFF, flags);
			Shape.CreateSphere(0xFF00FFFF, flags, p, 10);
			DebugTextWorldSpace.Create(world, "T+" + FormatEta(t), DebugTextFlags.ONCE | DebugTextFlags.CENTER | DebugTextFlags.FACE_CAMERA, p[0], p[1] + 20, p[2], 13, 0xFF00FFFF, 0x80000000);
			return;
		}
	}

	void StartPreview()
	{
		Recheck();
		m_bPreview = true;
		m_fPreviewStart = System.GetTickCount();
	}

	override array<ref WB_UIMenuItem> _WB_GetContextMenuItems()
	{
		return {new WB_UIMenuItem("R3D: check route", 0), new WB_UIMenuItem("R3D: preview flight (x4)", 1), new WB_UIMenuItem("R3D: print waypoint ETAs", 2)};
	}

	override void _WB_OnContextMenu(int id)
	{
		if (id == 0)
			Recheck(true);
		else if (id == 1)
			StartPreview();
		else if (id == 2)
		{
			Recheck();
			for (int i = 0; i < m_aEtas.Count(); i++)
				Print(string.Format("R3D Air Mission %1: WP %2 %3 at T+%4, %5", GetName(), i, m_aWaypoints[i].m_sName, FormatEta(m_aEtas[i]), GetWaypointWorld(i)), LogLevel.NORMAL);
		}
	}
#endif
}

//------------------------------------------------------------------------------------------------
//! One flight of a mission (server): the aircraft and crew, where it is on the route and which action is running
class R3D_AirMissionRun
{
	protected R3D_AirMissionEntity m_Mission;
	protected IEntity m_Aircraft;
	protected R3D_AutopilotComponent m_AP;
	protected ADM_AirplaneInput m_Input;
	protected R3D_ParatroopDropComponent m_Drop;
	protected R3D_ToggleAircraftRampAction m_Ramp;
	protected ref R3D_AirResupplyAircraft m_Def;
	protected ref array<IEntity> m_aCrew = {};
	protected ref array<IEntity> m_aTroops = {};
	protected int m_iIndex;
	protected int m_iAction = -1;
	protected ref R3D_AirAction m_Active;	// begun and not finished yet
	protected bool m_bFlying;		// on the leg to m_iIndex
	protected R3D_AirAction_Station m_ToStation;
	protected int m_iLegRoute;
	protected float m_fBestDistance;
	protected float m_fProgressUntil;
	protected bool m_bLegFailed;

	bool LegFailed() { return m_bLegFailed; }
	protected vector m_vLegDir;
	ref array<string> m_aFailed = {};
	bool m_bTaxiFromLanding;	//!< the landing just done is already taxiing on to the next action's node
	bool m_bAirborneAfterFail;	//!< a landing was given up in the air: the rest of its waypoint, on the ground, is left out
	protected bool m_bNoLanding;	// given up once in this mission
	protected bool m_bOver;
	protected bool m_bKeep;	// the aircraft and its crew stay when it is over
	protected R3D_AirAction_Attack m_RadioAttack;
	protected FuelManagerComponent m_RadioFuel;
	protected bool m_bEgressRequested;
	protected float m_fStartedAt;
	float m_fSpeedKmh;
	IEntity m_Dropped;
	bool m_bDropPrepared;	// GM run-in through the end of Clear

	R3D_AirMissionEntity GetMission() { return m_Mission; }
	IEntity GetAircraft() { return m_Aircraft; }
	R3D_AutopilotComponent GetAutopilot() { return m_AP; }

	//! The action after the one now running at this waypoint; null if it is the last one
	R3D_AirAction GetNextAction()
	{
		R3D_AirWaypoint wp = m_Mission.GetWaypoint(m_iIndex);
		if (!wp || !wp.m_aActions || !wp.m_aActions.IsIndexValid(m_iAction + 1))
			return null;
		return wp.m_aActions[m_iAction + 1];
	}
	ADM_AirplaneInput GetInput() { return m_Input; }
	R3D_ParatroopDropComponent GetDrop() { return m_Drop; }
	R3D_ToggleAircraftRampAction GetRamp() { return m_Ramp; }
	R3D_AirResupplyAircraft GetDef() { return m_Def; }
	int GetIndex() { return m_iIndex; }
	bool IsFlyingLeg() { return m_bFlying; }
	bool IsOver() { return m_bOver; }
	R3D_AirAction_Station GetStation() { return R3D_AirAction_Station.Cast(m_Active); }

	//! The radio CAS template has its attack on WP 1, egress on WP 2 and exit on WP 3.
	bool IsEgressing()
	{
		return m_RadioAttack && (m_bEgressRequested || m_iIndex >= 2);
	}

	//! Cancel from any phase. Release the trigger now and let AIM level the wings and pull out before turning.
	bool RequestEgress()
	{
		if (!m_RadioAttack || m_bOver || !m_Aircraft || !m_AP || IsEgressing())
			return false;
		m_bEgressRequested = true;
		m_RadioAttack.AbortRadio(this);
		if (m_AP.GetMode() == R3D_EAutopilotMode.AIM && !m_AP.IsAimPullingOut())
			m_AP.SetAimPoint(m_Aircraft.GetOrigin());	// passed point triggers AIM's normal pull-out
		Log("CAS: breaking off for egress");
		return true;
	}

	//! Seating is only a request to the character: this is whether someone really has the controls.
	bool HasPilot()
	{
		Vehicle aircraft = Vehicle.Cast(m_Aircraft);
		return aircraft && aircraft.GetPilot();
	}

	//! A load that is dropped first thing at this waypoint takes a while to roll out: it starts this far before, m
	protected float DropLead()
	{
		R3D_AirWaypoint wp = m_Mission.GetWaypoint(m_iIndex);
		if (!wp || !wp.m_aActions || wp.m_aActions.IsEmpty() || !R3D_AirAction_DropCargo.Cast(wp.m_aActions[0]))
			return 0;
		R3D_ParatroopDropComponent drop = GetDrop();
		if (!drop || !m_Aircraft.GetPhysics())
			return 0;
		return Math.Max(0, vector.Dot(m_Aircraft.GetPhysics().GetVelocity(), m_vLegDir)) * drop.CargoTravelTime();
	}

	float Now()
	{
		return GetGame().GetWorld().GetWorldTime() / 1000.0;
	}

	bool OnGround()
	{
		if (!m_Aircraft)
			return false;
		vector p = m_Aircraft.GetOrigin();
		return p[1] - m_Aircraft.GetWorld().GetSurfaceY(p[0], p[2]) < 6;
	}

	static const float GROUND_POINT_REACH = 200;	// m: a parked aircraft is at a waypoint on the ground within this

	//! On the ground and not on its way into the air
	bool IsParked()
	{
		if (!OnGround())
			return false;
		Physics ph = m_Aircraft.GetPhysics();
		return !ph || ph.GetVelocity().Length() < 15;
	}

	vector GetWaypointPos(int i)
	{
		return m_Mission.GetWaypointWorld(i);
	}

	//! An action could not do its job: logged, and listed in m_aFailed
	void Fail(string s)
	{
		m_aFailed.Insert(s);
		Log("FAILED: " + s);
	}

	void Log(string s)
	{
		string name = "(removed)";
		if (m_Mission)
			name = m_Mission.GetName();
		Print(string.Format("R3D_AirMission %1: %2", name, s), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	string Start(R3D_AirMissionEntity mission, int callerPlayerId = 0)
	{
		m_Mission = mission;
		m_fSpeedKmh = mission.m_fSpeedKmh;
		m_Def = FindDef(mission.m_sAircraft);
		m_bKeep = mission.m_bKeepAircraft;
		bool adopted = mission.m_UseAircraft != null;
		Resource res = Resource.Load(mission.m_sAircraft);
		if (!adopted && (!res || !res.IsValid()))
			return "Cannot load the aircraft " + mission.m_sAircraft;
		BaseWorld world = GetGame().GetWorld();
		vector p = mission.GetWaypointWorld(0);
		float yaw = mission.GetYawPitchRoll()[0];
		if (mission.CountWaypoints() > 1)
		{
			vector d = mission.GetWaypointWorld(1) - p;
			d[1] = 0;
			yaw = d.ToYaw();
		}
		if (mission.m_bStartOnGround)
			p[1] = world.GetSurfaceY(p[0], p[2]) + 0.5;
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		Math3D.AnglesToMatrix(Vector(yaw, 0, 0), sp.Transform);
		sp.Transform[3] = p;
		if (adopted)
			m_Aircraft = mission.m_UseAircraft;
		else
			m_Aircraft = GetGame().SpawnEntityPrefab(res, world, sp);
		if (!m_Aircraft)
			return "The aircraft could not be spawned";
		m_AP = R3D_AutopilotComponent.Cast(m_Aircraft.FindComponent(R3D_AutopilotComponent));
		if (!m_AP)
			return "The aircraft has no R3D_AutopilotComponent";
		m_Input = ADM_AirplaneInput.Cast(m_Aircraft.FindComponent(ADM_AirplaneInput));
		m_Drop = R3D_ParatroopDropComponent.Cast(m_Aircraft.FindComponent(R3D_ParatroopDropComponent));
		m_Ramp = FindRamp(m_Def.m_sRampSignal);
		if (mission.m_FlightCrew)
			m_aCrew = mission.m_FlightCrew;
		if (mission.m_FlightTroops)
			m_aTroops = mission.m_FlightTroops;
		Vehicle placed = Vehicle.Cast(mission.m_UseAircraft);
		if (!placed || !placed.GetPilot())
			SeatCrew();
		m_AP.SetNoBoarding(true);
		if (mission.CountWaypoints() >= 4 && mission.GetWaypoint(1).m_aActions)
		{
			foreach (R3D_AirAction action : mission.GetWaypoint(1).m_aActions)
			{
				R3D_AirAction_Attack attack = R3D_AirAction_Attack.Cast(action);
				if (attack && attack.IsRadio())
				{
					m_RadioAttack = attack;
					m_RadioFuel = FuelManagerComponent.Cast(m_Aircraft.FindComponent(FuelManagerComponent));
					break;
				}
			}
		}
		// A requested flight is paid for: refuse it here, so the request is refunded, sooner than launch it unflyable.
		if (m_RadioAttack && !m_Input)
			return "The aircraft has no flight controls";
		if (m_RadioAttack && m_aCrew.IsEmpty())
			return "No pilot available for the aircraft";
		if (callerPlayerId > 0 && GetGame().GetPlayerManager().IsPlayerConnected(callerPlayerId))
		{
			m_iCallerPlayerId = callerPlayerId;
			R3D_StoresFire.s_OnStoreLaunched.Insert(OnMissionStore);
		}
		if (!mission.m_sCargoPrefab.IsEmpty())
		{
			if (!LoadCargo(mission.m_sCargoPrefab) && adopted)
				return "The cargo could not be loaded";
		}
		if (!mission.m_sTroopGroup.IsEmpty())
		{
			LoadTroops(mission.m_sTroopGroup, mission.m_iTroops);
			if (adopted && m_aTroops.IsEmpty())
				return "No paratroopers could board";
		}
		if (!mission.m_bStartOnGround && (!adopted || mission.m_bHotStart))
			m_AP.HotStart(m_Mission.LegSpeed(0, m_fSpeedKmh) * m_AP.WeightFactor());
		m_fStartedAt = Now();
		m_iIndex = 0;
		m_bFlying = false;	// at the first point: its actions first
		m_iAction = -1;
		// Variants can share a resupply entry but have different names in GM flights.
		string aircraftName;
		if (mission.m_Planned)
			aircraftName = mission.m_Planned.GetAircraftName();
		if (aircraftName.IsEmpty())
			aircraftName = m_Def.m_sDisplayName;
		Log(string.Format("started: %1 at %2, heading %3, %4 waypoints", aircraftName, p, Math.Round(yaw), mission.CountWaypoints()));
		GetGame().GetCallqueue().CallLater(Tick, 250, true);
		return "";
	}

	protected int m_iCallerPlayerId;

	protected void OnMissionStore(IEntity aircraft, IEntity projectile, IEntity store)
	{
		// A ripple can still be releasing rounds after the autopilot lets go of the trigger.
		if (aircraft && aircraft == m_Aircraft)
			CreditCaller(projectile);
	}

	//! Server gun rounds carry the actual pilot as instigator. Proximity alone cannot establish ownership.
	void CreditGunRound(IEntity projectile, ShellMoveComponent shell)
	{
		if (m_iCallerPlayerId <= 0 || !shell.GetInstigator())
			return;
		Vehicle aircraft = Vehicle.Cast(m_Aircraft);
		IEntity shooter = shell.GetInstigator().GetInstigatorEntity();
		if (aircraft && shooter && shooter == aircraft.GetPilot())
			CreditCaller(projectile);
	}

	protected void CreditCaller(IEntity projectile)
	{
		if (!projectile || m_bOver || !GetGame().GetPlayerManager().IsPlayerConnected(m_iCallerPlayerId))
			return;
		// Movement and collision triggers can carry separate damage credit. Update both by ID so a
		// respawn does not transfer credit to the pilot or leave it on the caller's previous character.
		array<Managed> components = {};
		projectile.FindComponents(BaseProjectileComponent, components);
		foreach (Managed entry : components)
		{
			BaseProjectileComponent part = BaseProjectileComponent.Cast(entry);
			if (part && part.GetInstigator())
				part.GetInstigator().SetInstigatorByPlayerID(m_iCallerPlayerId);
		}
	}

	//! The air resupply catalog entry for the prefab (crew, ramp), or for the prefab it is a variant of (a paint
	//! scheme), else a default one
	protected R3D_AirResupplyAircraft FindDef(ResourceName prefab)
	{
		R3D_AirResupplyAircraft found = R3D_AirResupplyCatalog.FindForPrefab(prefab);
		if (found)
			return found;
		R3D_AirResupplyAircraft def = new R3D_AirResupplyAircraft();
		def.m_sPrefab = prefab;
		def.m_sDisplayName = FilePath.StripExtension(FilePath.StripPath(prefab));

		def.m_iCrew = 2;
		def.m_sRampOpenState = "Down";
		def.m_sRampClosedState = "Closed";
		def.m_fRampSeconds = 8;
		return def;
	}

	//------------------------------------------------------------------------------------------------
	protected void Tick()
	{
		if (m_bOver)
			return;
		if (!m_Mission)
		{
			Finish("the mission entity is gone", true);
			return;
		}
		if (!m_Aircraft || !m_AP)
		{
			Finish("the aircraft is gone", true);
			return;
		}
		SCR_DamageManagerComponent dmg = SCR_DamageManagerComponent.Cast(m_Aircraft.FindComponent(SCR_DamageManagerComponent));
		if (dmg && dmg.GetState() == EDamageState.DESTROYED)
		{
			Finish("the aircraft was destroyed", false);
			return;
		}
		if (m_Mission.m_fMaxSeconds > 0 && Now() - m_fStartedAt > m_Mission.m_fMaxSeconds)
		{
			Finish("time limit", true);
			return;
		}
		if (m_RadioAttack && m_iIndex < 2)
		{
			if (!m_bEgressRequested && m_RadioFuel && m_RadioFuel.GetTotalMaxFuel() > 0 && m_RadioFuel.GetTotalFuel() <= 0.1 * m_RadioFuel.GetTotalMaxFuel())
			{
				Log("CAS: fuel at reserve");
				RequestEgress();
			}
			if (m_bEgressRequested)
			{
				if (m_AP.GetMode() != R3D_EAutopilotMode.AIM)
				{
					m_iIndex = 2;
					m_iAction = -1;
					m_Active = null;	// AbortRadio already released it
					FlyLeg(m_Aircraft.GetOrigin());
				}
				return;
			}
		}
		if (m_bFlying)
		{
			// arrived: passed the line through the waypoint square to the leg (the autopilot turns for the next point
			// only after that), or close to it, or the autopilot finished the route
			vector to = GetWaypointPos(m_iIndex) - m_Aircraft.GetOrigin();
			to[1] = 0;
			float ahead = vector.Dot(to, m_vLegDir);
			// flying back for another run at it: straight on once far enough before it again
			bool gaveUp = false;	// it never got far enough back for another run: on without the drop
			if (m_bGoingBack)
			{
				gaveUp = Now() > m_fGoBackUntil;
				if (gaveUp || ahead > GO_BACK * 0.8)
				{
					m_bGoingBack = false;
					m_fProgressUntil = Now() + 240;
					m_fBestDistance = to.Length();
				}
				if (!gaveUp)
					return;
				m_iGoneBack = GO_BACK_TRIES;
			}
			if (m_Mission.m_Planned)
			{
				// Allow a wide initial turn. A stalled route or an orbit around
				// the extension must eventually hand back to the planner.
				if (to.Length() < m_fBestDistance - 50)
				{
					m_fBestDistance = to.Length();
					m_fProgressUntil = Now() + 240;
				}
				bool missed = IsReturnLeg() && to.Length() > R3D_AirAction_LeaveMap.REACH && m_AP.FinishedRoute(m_iLegRoute);
				if (gaveUp || missed || Now() > m_fProgressUntil)
				{
					m_bLegFailed = true;
					Finish("Could not reach the next flight point", false);
					return;
				}
			}
			bool passed = ahead <= DropLead() || gaveUp;
			// A circuit can begin on the autopilot's arrival, even if it turns short of the line.
			if (m_ToStation && m_AP.GetRouteSequence() == m_iLegRoute && (m_ToStation.Approach(m_Aircraft.GetOrigin()) || m_AP.GetRouteIndex() > 0))
				passed = true;
			// A mode left over from another action cannot complete this leg.
			if (!passed && to.Length() > 40 && !m_AP.FinishedRoute(m_iLegRoute))
				return;
			// A wide turn can cross the arrival line well away from the approach or exit.
			if (IsReturnLeg() && (to.Length() > R3D_AirAction_LeaveMap.REACH || !m_Mission.m_Planned.CommitDestination()))
				return;
			// a drop belongs over the waypoint: too far beside it, round again, then without the drop
			float beside = Math.Sqrt(Math.Max(to.LengthSq() - ahead * ahead, 0));
			m_bSkipDrops = false;
			if ((gaveUp || beside > m_Mission.m_fDropOffset) && m_Mission.m_fDropOffset > 0 && m_Mission.HasDrop(m_iIndex))
			{
				if (m_iGoneBack < GO_BACK_TRIES)
				{
					m_iGoneBack++;
					Log(string.Format("WP %1 passed %2 m to the side: another run at it", m_iIndex, Math.Round(beside)));
					GoBack();
					return;
				}
				Fail(string.Format("WP %1 passed %2 m to the side: no drop", m_iIndex, Math.Round(beside)));
				m_bSkipDrops = true;
			}
			m_iGoneBack = 0;
			m_bFlying = false;
			m_iAction = -1;
			Log(string.Format("at WP %1 %2 (T+%3 s)", m_iIndex, m_Mission.GetWaypoint(m_iIndex).m_sName, Math.Round(Now() - m_fStartedAt)));
		}
		// the waypoint's actions, one after the other
		R3D_AirWaypoint wp = m_Mission.GetWaypoint(m_iIndex);
		int count;
		if (wp.m_aActions)
			count = wp.m_aActions.Count();
		while (!m_bOver)
		{
			if (m_iAction >= 0 && m_iAction < count)
			{
				R3D_AirAction act = wp.m_aActions[m_iAction];
				if (act && !act.Update(this))
					return;
			}
			if (m_bOver)
				return;
			m_Active = null;
			m_iAction++;
			if (m_bAirborneAfterFail)
			{
				m_bNoLanding = true;
				if (m_iAction < count)
					Fail(string.Format("WP %1: no landing, the rest of it left out", m_iIndex));
				m_iAction = count;
			}
			m_bAirborneAfterFail = false;
			if (m_iAction >= count)
				break;
			while (m_bSkipDrops && m_iAction < count && wp.m_aActions[m_iAction] && wp.m_aActions[m_iAction].IsDrop())
				m_iAction++;
			if (m_iAction >= count)
				break;
			R3D_AirAction next = wp.m_aActions[m_iAction];
			if (next)
			{
				Log(string.Format("WP %1: %2", m_iIndex, next.Describe()));
				m_Active = next;
				next.Begin(this);
			}
		}
		if (m_bOver)
			return;
		// on to the next waypoint
		m_iIndex++;
		if (m_iIndex >= m_Mission.CountWaypoints())
		{
			if (m_Mission.m_bDespawnAtEnd)
				Finish("route flown", true);
			else
				Finish("route flown (aircraft left circling the last point)", false);
			return;
		}
		// A timed circuit can end kilometres from its centre. Measure the next leg from the aircraft.
		bool leftStation = count > 0 && R3D_AirAction_Station.Cast(wp.m_aActions[0]);
		vector from = m_Aircraft.GetOrigin();
		// The previous point may be the start of a long action. Its departure line
		// can already be behind the aircraft, even with kilometres left to fly.
		bool leftRun = m_Mission.m_Planned && count > 0 && R3D_AirAction_Attack.Cast(wp.m_aActions[count - 1]);
		if (!IsReturnLeg() && !leftStation && !leftRun && m_iIndex > 0 && !(m_RadioAttack && m_iIndex == 2))
			from = GetWaypointPos(m_iIndex - 1);
		// a taxi or takeoff that failed, or a route with no takeoff in it: a parked aircraft is not sent along the route
		if (IsParked())
		{
			vector next = GetWaypointPos(m_iIndex);
			if (m_Mission.IsGroundPoint(m_iIndex) && vector.DistanceXZ(next, m_Aircraft.GetOrigin()) < GROUND_POINT_REACH)
			{
				m_bFlying = false;	// it stands there already: that point's actions next
				m_iAction = -1;
				return;
			}
			Fail(string.Format("still on the ground, cannot fly to WP %1", m_iIndex));
			Finish("no takeoff", true);
			return;
		}
		// flying (a landing was given up), and the next point is on the ground: there is no way there
		if (m_bNoLanding && m_Mission.IsGroundPoint(m_iIndex) && !OnGround())
		{
			Fail(string.Format("in the air, cannot go to WP %1 on the ground", m_iIndex));
			Finish("no landing", true);
			return;
		}
		FlyLeg(from);
	}

	static const float GO_BACK = 6000;		// m before the waypoint
	static const int GO_BACK_TRIES = 2;
	static const float GO_BACK_TIME = 600;	// s to get there
	protected bool m_bGoingBack;
	protected float m_fGoBackUntil;
	protected int m_iGoneBack;
	protected bool m_bSkipDrops;			// at this waypoint

	//! The same leg once more: back to a point well before the waypoint, then over it
	protected void GoBack()
	{
		vector p = GetWaypointPos(m_iIndex);
		m_bGoingBack = true;
		m_fGoBackUntil = Now() + GO_BACK_TIME;
		vector back = p - m_vLegDir * GO_BACK;
		if (m_Mission.m_Planned)
		{
			if (!R3D_PlannedFlight.InFlightBounds(back))
			{
				m_bLegFailed = true;
				Finish("Retry point outside the flight limits", false);
				return;
			}
			m_AP.EngageRoute({back, p, R3D_PlannedFlight.Extension(p, m_vLegDir)}, m_fSpeedKmh);
		}
		else
			m_AP.EngageRoute({back, p, p + m_vLegDir * 5000}, m_fSpeedKmh);
		m_iLegRoute = m_AP.GetRouteSequence();
	}

	//! Arrival uses the actual leg direction, including when breaking off far from the initial point.
	protected void FlyLeg(vector from)
	{
		m_fSpeedKmh = m_Mission.LegSpeed(m_iIndex, m_fSpeedKmh);
		// the leg to this point and on to the next one, so the autopilot flies through the point instead of circling it
		vector p = GetWaypointPos(m_iIndex);
		m_vLegDir = p - from;
		m_vLegDir[1] = 0;
		vector remaining = p - m_Aircraft.GetOrigin();
		remaining[1] = 0;
		if (m_vLegDir.LengthSq() < 1 || (m_Mission.m_Planned && vector.Dot(remaining, m_vLegDir) <= 0))
		{
			// Co-located points, or already past the nominal line when the leg starts.
			m_vLegDir = remaining;
			if (m_vLegDir.LengthSq() < 10000 && (!m_Mission.m_Planned || remaining.LengthSq() < 1))
				m_vLegDir = m_Aircraft.GetTransformAxis(2);
			m_vLegDir[1] = 0;
		}
		m_vLegDir.Normalize();
		if (m_Mission.m_Planned && !R3D_PlannedFlight.InFlightBounds(p))
		{
			m_bLegFailed = true;
			Finish("Destination outside the flight limits", false);
			return;
		}
		m_fBestDistance = remaining.Length();
		m_fProgressUntil = Now() + 240;
		array<vector> pts = {p};
		R3D_AirWaypoint waypoint = m_Mission.GetWaypoint(m_iIndex);
		m_ToStation = null;
		if (waypoint.m_aActions && !waypoint.m_aActions.IsEmpty())
			m_ToStation = R3D_AirAction_Station.Cast(waypoint.m_aActions[0]);
		if (m_ToStation && m_ToStation.m_Task.m_Patrol)
			m_fSpeedKmh = m_ToStation.Speed(m_AP);	// actual departure load, including fuel and crew
		if (!m_ToStation && m_iIndex + 1 < m_Mission.CountWaypoints() && !m_Mission.IsGroundPoint(m_iIndex + 1))
			pts.Insert(GetWaypointPos(m_iIndex + 1));
		else if (m_Mission.m_Planned)
			pts.Insert(R3D_PlannedFlight.Extension(p, m_vLegDir));
		else
			pts.Insert(p + m_vLegDir * 5000);	// the autopilot circles the last point of a route well before it
		m_AP.EngageRoute(pts, m_fSpeedKmh);
		m_iLegRoute = m_AP.GetRouteSequence();
		m_bFlying = true;
		if (IsReturnLeg())
			m_Mission.m_Planned.Returning(m_iIndex);
	}

	protected bool IsReturnLeg()
	{
		return m_Mission.m_Planned && m_iIndex == m_Mission.CountWaypoints() - 1;
	}

	//! On its way to a waypoint, none of whose actions has begun
	bool IsOnLeg()
	{
		return m_bFlying;
	}

	//! The paratroopers it was loaded with
	void GetTroops(notnull array<IEntity> troops)
	{
		troops.Copy(m_aTroops);
	}

	//! Seated in this mission's aircraft (someone who got out may be sitting in another vehicle), and not a player's
	protected static bool IsAboard(IEntity who, IEntity aircraft)
	{
		ChimeraCharacter ch = ChimeraCharacter.Cast(who);
		if (!ch || !aircraft || !ch.GetCompartmentAccessComponent())
			return false;
		if (SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(ch) > 0)
			return false;
		BaseCompartmentSlot seat = ch.GetCompartmentAccessComponent().GetCompartment();
		return seat && seat.GetOwner() && seat.GetOwner().GetRootParent() == aircraft;
	}

	protected bool m_bLeftMap;
	bool DidLeaveMap() { return m_bLeftMap; }

	//! An aircraft that was to stay in the world goes with the mission after all
	void ReleaseAircraft()
	{
		m_bKeep = false;
	}

	bool ReleasingLoad()
	{
		return (m_Active && m_Active.IsDrop()) || (m_Drop && (m_Drop.IsDropping() || m_Drop.IsCargoLeaving()));
	}

	//! The mission is over: the aircraft and crew are removed when `remove`
	void Finish(string why, bool remove)
	{
		if (m_bOver)
			return;
		m_bOver = true;
		if (m_bDropPrepared && m_Aircraft)
		{
			if (m_Drop)
				m_Drop.SetJumpLight(R3D_EJumpLight.OFF);
			if (m_Ramp)
				m_Ramp.SetStateByName(m_Def.m_sRampClosedState);
			if (m_Input)
				m_Input.SetPilotFlaps(0);
			m_bDropPrepared = false;
		}
		if (m_Active)
			m_Active.Stop(this);
		m_Active = null;
		if (m_RadioAttack)
			m_RadioAttack.EndRadio();
		if (m_iCallerPlayerId > 0)
			R3D_StoresFire.s_OnStoreLaunched.Remove(OnMissionStore);
		GetGame().GetCallqueue().Remove(Tick);
		if (m_Mission)
			Log("over: " + why);
		if (m_bKeep && m_AP)
			m_AP.SetNoBoarding(false);
		if (!remove || m_bKeep)
			return;
		bool removed = RemoveFlight(m_Aircraft, m_aCrew, m_aTroops);
		m_bLeftMap = removed && m_Mission && m_Mission.m_Planned;
		m_Aircraft = null;
	}

	static bool RemoveFlight(IEntity aircraft, notnull array<IEntity> crew, notnull array<IEntity> troops)
	{
		if (!R3D_AirCrew.HasPlayer(crew) && !R3D_AirCrew.HasPlayerAboard(aircraft))
		{
			foreach (IEntity t : troops)
			{
				if (IsAboard(t, aircraft))
					SCR_EntityHelper.DeleteEntityAndChildren(t);
			}
		}
		troops.Clear();
		return R3D_AirCrew.Remove(crew, aircraft);
	}

	//------------------------------------------------------------------------------------------------
	protected R3D_ToggleAircraftRampAction FindRamp(string signal)
	{
		if (signal.IsEmpty())
			return null;
		ActionsManagerComponent am = ActionsManagerComponent.Cast(m_Aircraft.FindComponent(ActionsManagerComponent));
		if (!am)
			return null;
		array<BaseUserAction> actions = {};
		am.GetActionsList(actions);
		foreach (BaseUserAction a : actions)
		{
			R3D_ToggleAircraftRampAction r = R3D_ToggleAircraftRampAction.Cast(a);
			if (r && r.GetSignalName() == signal)
				return r;
		}
		return null;
	}

	protected void SeatCrew()
	{
		m_Mission.SetCrewFaction("");	// not the last flight's
		ResourceName crew = m_Mission.m_sCrewPrefab;
		if (crew.IsEmpty())
			crew = m_Def.m_sCrewPrefab;
		if (crew.IsEmpty())
			return;
		Resource res = Resource.Load(crew);
		BaseCompartmentManagerComponent cm = BaseCompartmentManagerComponent.Cast(m_Aircraft.FindComponent(BaseCompartmentManagerComponent));
		if (!res || !res.IsValid() || !cm)
			return;
		array<BaseCompartmentSlot> all = {};
		cm.GetCompartments(all);
		array<BaseCompartmentSlot> seats = {};
		int want = m_Def.m_iCrew;
		if (m_Def.m_aCrewSeats && !m_Def.m_aCrewSeats.IsEmpty())
		{
			want = m_Def.m_aCrewSeats.Count();
			foreach (string name : m_Def.m_aCrewSeats)
			{
				foreach (BaseCompartmentSlot s : all)
				{
					if (s.GetCompartmentUniqueName() == name)
						seats.Insert(s);
				}
			}
		}
		else
		{
			foreach (BaseCompartmentSlot s2 : all)
			{
				if (s2.GetType() == ECompartmentType.PILOT)
					seats.Insert(s2);
			}
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = m_Aircraft.GetOrigin();
		foreach (BaseCompartmentSlot seat : seats)
		{
			if (m_aCrew.Count() >= want)
				break;
			if (seat.GetOccupant())
				continue;
			IEntity c = GetGame().SpawnEntityPrefab(res, m_Aircraft.GetWorld(), sp);
			FactionAffiliationComponent side;
			if (c)
				side = FactionAffiliationComponent.Cast(c.FindComponent(FactionAffiliationComponent));
			if (side && m_Mission.m_bCrewJoinsFaction && !m_Mission.m_sFaction.IsEmpty() && side.GetAffiliatedFactionKey() != m_Mission.m_sFaction)
				side.SetAffiliatedFactionByKey(m_Mission.m_sFaction);
			SCR_CompartmentAccessComponent acc;
			if (c)
				acc = SCR_CompartmentAccessComponent.Cast(c.FindComponent(SCR_CompartmentAccessComponent));
			if (!acc || !acc.MoveInVehicle(seat.GetOwner(), seat.GetType(), false, seat))
			{
				if (c)
					SCR_EntityHelper.DeleteEntityAndChildren(c);
				continue;
			}
			m_aCrew.Insert(c);
			if (side)
				m_Mission.SetCrewFaction(side.GetAffiliatedFactionKey());
		}
	}

	//! Members of a group prefab in the free cargo seats (not the crew's)
	protected void LoadTroops(ResourceName group, int most)
	{
		Resource gres = Resource.Load(group);
		BaseCompartmentManagerComponent cm = BaseCompartmentManagerComponent.Cast(m_Aircraft.FindComponent(BaseCompartmentManagerComponent));
		if (!gres || !gres.IsValid() || !cm)
		{
			Fail("paratroopers not loaded (no group prefab or no seats)");
			return;
		}
		array<ResourceName> slots = {};
		IEntitySource gsrc = gres.GetResource().ToEntitySource();
		if (gsrc)
			gsrc.Get("m_aUnitPrefabSlots", slots);
		array<BaseCompartmentSlot> all = {};
		cm.GetCompartments(all);
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = m_Aircraft.GetOrigin();
		int i;
		foreach (BaseCompartmentSlot s : all)
		{
			if (m_aTroops.Count() >= most || i >= slots.Count())
				break;
			if (s.GetType() != ECompartmentType.CARGO || s.GetOccupant() || (m_Drop && m_Drop.IsCrewSeat(s)))
				continue;
			Resource cres = Resource.Load(slots[i]);
			i++;
			if (!cres || !cres.IsValid())
				continue;
			IEntity c = GetGame().SpawnEntityPrefab(cres, m_Aircraft.GetWorld(), sp);
			SCR_CompartmentAccessComponent acc;
			if (c)
				acc = SCR_CompartmentAccessComponent.Cast(c.FindComponent(SCR_CompartmentAccessComponent));
			if (!acc || !acc.MoveInVehicle(s.GetOwner(), s.GetType(), false, s))
			{
				if (c)
					SCR_EntityHelper.DeleteEntityAndChildren(c);
				continue;
			}
			m_aTroops.Insert(c);
		}
		Log(string.Format("%1 paratroopers seated", m_aTroops.Count()));
	}

	protected bool LoadCargo(ResourceName prefab)
	{
		R3D_AircraftCargoComponent cargo = R3D_AircraftCargoComponent.Find(m_Aircraft);
		Resource res = Resource.Load(prefab);
		if (!cargo || !res || !res.IsValid())
		{
			Log("cargo not loaded (no hold or no prefab)");
			return false;
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = m_Aircraft.GetOrigin();
		IEntity e = GetGame().SpawnEntityPrefab(res, m_Aircraft.GetWorld(), sp);
		if (!e || !cargo.SetCargo(e))
		{
			if (e)
				SCR_EntityHelper.DeleteEntityAndChildren(e);
			Log("cargo could not be loaded");
			return false;
		}
		return true;
	}
}
