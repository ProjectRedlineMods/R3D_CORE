class R3D_AutopilotTaxiClass : R3D_AutopilotTakeoffClass
{
}

//! The autopilot on the ground: taxi paths, turns, turning round on the runway, and what comes after a landing
class R3D_AutopilotTaxi : R3D_AutopilotTakeoff
{
	protected static const float TURNOFF_DECEL = 1.5;	// braking a rollout can still do for a turnoff, m/s each second
	protected static const float END_TURN_AHEAD = 150;	// m from where it slowed down to the centre of the turn back
	protected static const float END_TURN_SHIFT = 2.7;	// a tightened turn back is moved to the right: clearance x this x the share cut off its radius, at most the clearance itself
	protected static const float TAXI_DECEL = 0.8;	// braking a taxi plans for into a corner, m/s each second

	[Attribute("25", UIWidgets.EditBox, "Taxi speed on straight taxiways, km/h", category: "Taxi")]
	protected float m_fTaxiSpeed;

	[Attribute("0", UIWidgets.EditBox, "Taxi after a landing: when the way off lies behind, roll on and turn round at the runway's end across its width on a circle of this radius, m (the nose wheel's tightest turn), instead of turning on the spot where it stopped. 0: off", category: "Taxi")]
	protected float m_fGroundTurnRadius;

	float GetGroundTurnRadius() { return m_fGroundTurnRadius; }

	[Attribute("2.5", UIWidgets.EditBox, "Runway-end turn: half the distance across the outer main wheels, m, used only when no wheel is on the ground to measure (the turn measures each wheel's swept circle and tightens its radius to fit a narrow runway)", category: "Taxi")]
	protected float m_fGroundHalfTrack;

	[Attribute("0.6", UIWidgets.EditBox, "Tightest runway-end or Game Master parking turn, as a fraction of m_fGroundTurnRadius", category: "Taxi")]
	protected float m_fGroundMinRadiusFrac;

	[Attribute("1.5", UIWidgets.EditBox, "Runway-end turn: room kept between the outermost wheel's swept circle and the runway edge, m (the path is not followed exactly)", category: "Taxi")]
	protected float m_fGroundTurnClearance;

	[Attribute("10", UIWidgets.EditBox, "Wheelbase, nose wheel to main wheels, metres (for the steering)", category: "Taxi")]
	protected float m_fWheelbase;

	[Attribute("1.5", UIWidgets.EditBox, "The taxi ends this close to the last point, metres", category: "Taxi")]
	protected float m_fTaxiStopRadius;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected ref array<vector> m_aTaxiPath = {};	// TAXI: points to follow, the last one is where it stops

	[RplProp(condition: RplCondition.OwnerOnly)]
	protected vector m_vTaxiStart;

	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bPlaceTaxi;	// a transport returning to a Game Master parking place

	// taxi and takeoff (on the simulating machine)
	protected int m_iTaxiSeqSeen;
	protected int m_iTaxiSeg;
	protected bool m_bTaxiDone;
	protected bool m_bTaxiDoneSent;
	protected float m_fTaxiThrottleTrim;
	protected float m_fTaxiRemaining;
	protected float m_fTaxiWantKmh;
	protected string m_sNextTaxiNode;
	protected bool m_bExitMissed;	// an exit it was too fast for: straight on until slow
	protected bool m_bTaxiTurnedRound;	// turned round at the start of the taxi and not yet back on the path
	protected bool m_bTaxiByTurnoff;	// authority: this taxi leaves the runway by a turnoff set on it
	protected string m_sEndTurnNode;
	static const float TAKEOFF_HANDOVER = 25;	//!< a queued takeoff takes over this far before the taxi's last point, metres
	static const float TAXI_REACH = 100;	// m from the last point a taxi may end

	//! Server: where the finished command was to end, by its own record of it
	protected bool IsAtEndOf(R3D_EAutopilotMode mode, vector pos)
	{
		if (mode == R3D_EAutopilotMode.TAXI)
			return m_aTaxiPath.IsEmpty() || vector.DistanceXZ(pos, m_aTaxiPath[m_aTaxiPath.Count() - 1]) < TAXI_REACH;
		if (mode != R3D_EAutopilotMode.LAND)
			return true;
		// (well beside and past the runway too: a landing can run off it)
		vector dir, right;
		RunwayAxes(dir, right);
		vector to = pos - m_vRwyThreshold;
		float along = vector.Dot(to, dir);
		return along > -500 && along < m_fRwyLength + 500 && Math.AbsFloat(vector.Dot(to, right)) < 200;
	}

	//------------------------------------------------------------------------------------------------
	// Taxi and takeoff

	//! On the ground: follow points (x, -, z) at taxi speed (km/h; 0 for m_fTaxiSpeed), slowing for the turns, and
	//! stop on the last point with the parking brake set. Then the autopilot disengages.
	void EngageTaxi(notnull array<vector> path, float speedKmh = 0)
	{
		StartTaxi(path, speedKmh, false);
	}

	protected void StartTaxi(notnull array<vector> path, float speedKmh, bool placeTaxi)
	{
		if (!IsAuthority() || path.IsEmpty())
			return;
		ClearQueued();	// (SetTakeoffAfterTaxi is called after this)
		// a cold aircraft is started first; the taxi waits for the engines (see EnginesReady)
		if (m_Controller && (!m_Controller.IsEngineOn() || !m_Controller.IsAnyEngineOn()))
		{
			m_bColdStart = true;
			m_iColdStartSeq++;	// the wait runs afresh from this start, on whichever machine simulates
			m_Controller.StartEngines();
		}
		else if (m_fEngineStartAt < 0 || GetOwner().GetWorld().GetWorldTime() / 1000.0 - m_fEngineStartAt >= m_fEngineStartTime)
		{
			// warm (a wait still running is kept: a repeated command must not cut it short; by the clock, since with a
			// client simulating the aircraft nothing here clears the start time)
			m_bColdStart = false;
			m_fEngineStartAt = -1;
		}
		m_eMode = R3D_EAutopilotMode.TAXI;
		m_bTaxiByTurnoff = false;
		m_bPlaceTaxi = placeTaxi;
		m_vTaxiStart = GetOwner().GetOrigin();
		m_aTaxiPath.Copy(path);
		m_fSpeed = m_fTaxiSpeed;
		if (speedKmh > 0)
			m_fSpeed = speedKmh;
		m_iTaxiSeq++;
		StartTaxiLocal();
		Replication.BumpMe();
	}

	//! Taxi through an airfield's taxi network to one of its nodes. False if there is no way there.
	bool EngageTaxiTo(notnull R3D_AirfieldData airfield, string node, float speedKmh = 0)
	{
		if (!IsAuthority() || !R3D_PlannedFlight.CanTaxiTo(GetOwner(), node))
			return false;
		IEntity owner = GetOwner();
		array<vector> path = {};
		vector fwd = owner.GetTransformAxis(2);
		if (!airfield.FindTaxiPath(owner.GetOrigin(), fwd, node, path, GetSpan()))
			return false;
		// the way leads back past the tail and there is no paved room to turn round: the way round ahead, if there is
		// one (Arland dump, arrived by the runway's far turnoff)
		array<vector> ahead = {};
		if (m_fGroundTurnRadius > 0 && LeadsBack(path, owner.GetOrigin(), fwd) && !IsTurnPaved(airfield, 1) && !IsTurnPaved(airfield, -1) && airfield.FindTaxiPathAhead(owner.GetOrigin(), fwd, node, ahead, GetSpan()))
			path = ahead;
		// a turn round where it stands: rather roll on ahead, if that is not much further
		else if (LeadsBack(path, owner.GetOrigin(), fwd) && airfield.FindTaxiPathAhead(owner.GetOrigin(), fwd, node, ahead, GetSpan()) && PathLength(ahead) <= PathLength(path) + ROLL_ON_FURTHER)
			path = ahead;
		DrivePathTo(airfield, node, path, speedKmh);
		return true;
	}

	protected static const float HAIRPIN_REACH = 10;	// metres short of a hairpin corner where the next leg takes over
	protected float m_fNextExitLook;	// ms, world time: a search of the taxiways every frame is not needed for that
	protected static const float RETRY_EXIT_MS = 3;	// landing roll, m/s: above this a missed exit is tried again further on
	protected static const float PARK_STRAIGHT = 4;	// last metres onto a parking spot, straight
	protected static const float ROLL_ON_FURTHER = 300;	// metres further it taxies to save a turn on the spot
	protected static const float LINEUP_TURN_RADIUS = 12;	// line-up turn of an aircraft with no m_fGroundTurnRadius

	//! Metres along a taxi path from where the aircraft stands
	protected float PathLength(notnull array<vector> path)
	{
		float length = 0;
		vector at = GetOwner().GetOrigin();
		foreach (vector p : path)
		{
			length += vector.DistanceXZ(at, p);
			at = p;
		}
		return length;
	}

	//! Wing span, metres (from the model's bounds): which taxiways the aircraft fits
	float GetSpan()
	{
		vector mins, maxs;
		GetOwner().GetBounds(mins, maxs);
		return maxs[0] - mins[0];
	}

	//! Corners of a taxi path rounded as widely as the tarmac allows (see R3D_AirfieldData.RoundCorners)
	void RoundTaxiCorners(R3D_AirfieldData af, notnull array<vector> path)
	{
		vector pos = GetOwner().GetOrigin();
		// parked with the way out to the side: ahead first, then the turn
		vector nose = GetOwner().GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		vector wayOut = path[0] - pos;
		wayOut[1] = 0;
		Physics ph = GetOwner().GetPhysics();
		if (wayOut.Length() > 20 && Math.AbsFloat(vector.Dot(wayOut.Normalized(), nose)) < 0.7 && (!ph || ph.GetVelocity().Length() < 1.5))
		{
			float r = m_fGroundTurnRadius;
			if (r <= 0)
				r = LINEUP_TURN_RADIUS;
			vector corner;
			// with the usual clearance beside the wheels, else with less
			array<float> clearances = {Math.Max(m_fGroundTurnClearance, 1.5), 1.5, 0.5};
			foreach (float clearance : clearances)
			{
				if (!af.FindTurnOut(pos, nose, path[0], r, m_fGroundHalfTrack + clearance, corner))
					continue;
				array<vector> turned = {};
				turned.Copy(path);
				turned.InsertAt(corner, 0);
				af.RoundCorners(pos, turned, m_fGroundHalfTrack + clearance);
				if (vector.DistanceXZ(turned[0], corner) < 0.5)
					continue;	// that corner does not round on the tarmac
				path.Copy(turned);
				return;
			}
		}
		af.RoundCorners(pos, path, m_fGroundHalfTrack + Math.Max(m_fGroundTurnClearance, 1.5), LeadsBack(path, pos, GetOwner().GetTransformAxis(2)));
	}

	//! The same for the part of a path that begins at another point than the aircraft's
	void RoundTaxiCornersFrom(R3D_AirfieldData af, vector start, notnull array<vector> path)
	{
		af.RoundCorners(start, path, m_fGroundHalfTrack + Math.Max(m_fGroundTurnClearance, 1.5));
	}

	//! Keep the parking controls with the taxi command, including when a client drives the path.
	protected void DrivePathTo(R3D_AirfieldData af, string node, notnull array<vector> path, float speedKmh = 0)
	{
		PreparePath(af, node, path);
		R3D_AirfieldSpot spot = af.FindHeadingSpot(node);
		StartTaxi(path, speedKmh, m_fGroundTurnRadius > 0 && spot && spot.m_bPlace);
	}

	//! What a route through the taxi network still needs before it is driven: the turn at its end and rounded corners
	protected void PreparePath(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		AddLineupTurn(af, node, path);
		bool turned = AddParkingTurn(af, node, path);
		if (!turned && AddPlaceTurn(af, node, path))
			return;	// rounded already
		RoundTaxiCorners(af, path);
	}

	//! The path ends on a parking spot with a set heading, coming in across it: along the apron behind the spot, then a
	//! quarter turn onto the spot, so the aircraft stands with its nose to the way out
	protected bool AddParkingTurn(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		R3D_AirfieldSpot spot = af.FindHeadingSpot(node);
		if (!spot || path.IsEmpty())
			return false;
		vector p = path[path.Count() - 1];
		p[1] = 0;
		vector from = GetOwner().GetOrigin();
		if (path.Count() > 1)
			from = path[path.Count() - 2];
		from[1] = 0;
		vector h = Vector(Math.Sin(spot.m_fHeading * Math.DEG2RAD), 0, Math.Cos(spot.m_fHeading * Math.DEG2RAD));
		vector across = Vector(h[2], 0, -h[0]);
		if (vector.Dot(p - from, across) < 0)
			across = -across;
		float r = spot.m_fTurnRoom - PARK_STRAIGHT;
		if (r < R3D_AirfieldData.ROUND_MIN || vector.Dot(p - from, across) < r + 30)
			return false;	// no room, or it comes from ahead or behind: it stops as it arrives
		vector s = p - h * PARK_STRAIGHT;
		vector c = s - across * r;
		array<vector> turn = {};
		turn.Insert(c - h * r - across * 15);
		int steps = Math.Ceil(r * Math.PI * 0.5 / 4);
		for (int i = 0; i <= steps; i++)
		{
			float ang = Math.PI * 0.5 * i / steps;
			turn.Insert(c - h * (r * Math.Cos(ang)) + across * (r * Math.Sin(ang)));
		}
		turn.Insert(p);
		vector at = from;
		foreach (vector t : turn)
		{
			if (af.HasPavedAreas() && !af.IsPavedStrip(at, t, m_fGroundHalfTrack))
				return false;	// not enough tarmac for it: it stops as it arrives
			at = t;
		}
		path.RemoveOrdered(path.Count() - 1);
		path.InsertAll(turn);
		return true;
	}

	protected static const float PLACE_TURN_REACH = 160;	// metres of the way in, from the place back, where the turn may begin

	//! The path ends on a place an aircraft was put by hand (R3D_AirfieldData.AddPlace), which may face any way: leave the
	//! way in somewhere along its last part, on two curves with a straight between, so that it stands there as it did.
	//! Where the tarmac has no room for that, as near to that heading as it goes. False: it stops as it arrives.
	protected bool AddPlaceTurn(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		R3D_AirfieldSpot spot = af.FindHeadingSpot(node);
		int at = af.FindNode(node);
		if (!spot || at < 0 || !af.m_aTaxiNodes[at].m_bPlace || path.IsEmpty() || !af.HasPavedAreas())
			return false;
		vector goal = path[path.Count() - 1];
		goal[1] = 0;
		array<vector> way = {};
		way.Copy(path);
		RoundTaxiCorners(af, way);
		way.InsertAt(GetOwner().GetOrigin(), 0);

		// Points along the way in where the turn may begin, working back from the place.
		array<vector> from = {};
		array<vector> dirs = {};
		array<int> legs = {};
		float left = 0;
		for (int i = way.Count() - 1; i > 0 && left < PLACE_TURN_REACH; i--)
		{
			vector d = way[i] - way[i - 1];
			d[1] = 0;
			float len = d.Length();
			if (len < 0.5)
				continue;
			d = d * (1 / len);
			// A nearby node may lead straight back to the place. Start the swing before
			// that hairpin so the transport never has to reverse direction at a point.
			if (m_fGroundTurnRadius > 0 && i == way.Count() - 1 && i > 1 && len < PLACE_TURN_REACH)
			{
				vector incoming = way[i - 1] - way[i - 2];
				incoming[1] = 0;
				if (vector.Dot(incoming, d) < -0.5 * incoming.Length())
				{
					left += len;
					continue;
				}
			}
			for (float back = 0; back < len && left + back < PLACE_TURN_REACH; back += 6)
			{
				vector b = way[i] - d * back;
				b[1] = 0;
				from.Insert(b);
				dirs.Insert(d);
				legs.Insert(i);
			}
			left += len;
		}

		float full = m_fGroundTurnRadius;
		if (full <= 0)
			full = LINEUP_TURN_RADIUS;
		float minimum = Math.Max(m_fGroundTurnRadius * m_fGroundMinRadiusFrac, R3D_AirfieldData.ROUND_MIN);
		array<float> radii = {full, Math.Max(full * 0.8, minimum)};
		// A transport may need a tighter turn to face the original way on a shallow apron.
		// Try progressively tighter curves before resorting to full lock.
		if (m_fGroundTurnRadius > 0 && minimum < radii[1])
		{
			radii.Insert((radii[1] + minimum) * 0.5);
			if (minimum + 1 < radii[2])
				radii.Insert(minimum + 1);
			radii.Insert(minimum);
		}
		array<vector> best = {};
		array<vector> turn = {};
		int bestLeg;
		// Give a transport a full turn radius to straighten after the swing. Retry the same
		// heading at 4 m if the longer straight would force a minimum-radius turn.
		for (int attempt = 0; attempt <= 6 && best.IsEmpty(); attempt++)
		{
			int off = Math.Max(0, attempt - 1) * 15;
			float straight = PARK_STRAIGHT;
			if (attempt == 0)
			{
				if (m_fGroundTurnRadius <= PARK_STRAIGHT)
					continue;
				straight = m_fGroundTurnRadius;
			}
			float bestLength = 1e12;
			for (int side = -1; side <= 1; side += 2)
			{
				float h = (spot.m_fHeading + off * side) * Math.DEG2RAD;
				vector nose = Vector(Math.Sin(h), 0, Math.Cos(h));
				foreach (int ri, float r : radii)
				{
					if (attempt == 0 && r <= minimum)
						break;
					if (ri >= 2 && (off > 0 || !best.IsEmpty()))
						break;	// only to recover the requested heading when neither usual radius fits
					// On the shallowest aprons, trade half a metre of straight for
					// a metre more turn radius before trying the tightest curve.
					float lead = straight;
					if (attempt == 1 && r > minimum && r <= minimum + 1)
						lead -= 0.5;
					foreach (int k, vector b : from)
					{
						for (int shape = 0; shape < 4; shape++)
						{
							float length = CurvesTo(b, dirs[k], goal - nose * lead, nose, r, shape, turn);
							// the way in up to there counts too; a tighter turn only where the usual one has no room
							if (length < 0)
								continue;
							length = length - vector.DistanceXZ(b, goal);
							if (r < full)
								length = length + 40;
							if (length >= bestLength || length > 250)
								continue;
							turn.Insert(goal);
							if (!IsWayPaved(af, b, turn))
								continue;
							bestLength = length;
							bestLeg = legs[k];
							best.Copy(turn);
							best.InsertAt(b, 0);
						}
					}
				}
				if (off == 0)
					break;
			}
		}
		if (best.IsEmpty())
			return false;
		path.Clear();
		for (int i = 1; i < bestLeg; i++)
			path.Insert(way[i]);
		path.InsertAll(best);
		return true;
	}

	protected bool IsWayPaved(R3D_AirfieldData af, vector from, notnull array<vector> way)
	{
		foreach (vector p : way)
		{
			if (vector.DistanceXZ(from, p) > 0.2 && !af.IsPavedStrip(from, p, m_fGroundHalfTrack))
				return false;
			from = p;
		}
		return true;
	}

	//! Curve, straight, curve from a (heading da) to b (heading db), all flat. shape: bit 0 the first curve to the left, bit 1
	//! the second one. Metres long, points every 4 m or so into `outPoints` (not a itself); -1: no such way
	protected static float CurvesTo(vector a, vector da, vector b, vector db, float r, int shape, notnull array<vector> outPoints)
	{
		outPoints.Clear();
		int s1 = 1;	// to the right
		if (shape & 1)
			s1 = -1;
		int s2 = 1;
		if (shape & 2)
			s2 = -1;
		vector c1 = a + Vector(da[2], 0, -da[0]) * (r * s1);
		vector c2 = b + Vector(db[2], 0, -db[0]) * (r * s2);
		vector between = c2 - c1;
		between[1] = 0;
		float dist = between.Length();
		vector dir;		// of the straight
		if (s1 == s2)
		{
			if (dist < 0.5)
				return -1;
			dir = between * (1 / dist);
		}
		else
		{
			if (dist < 2 * r + 0.1)
				return -1;
			// the straight crosses the line between the centres
			vector u = between * (1 / dist);
			vector right = Vector(u[2], 0, -u[0]);
			float sinA = 2 * r / dist;
			dir = u * Math.Sqrt(1 - sinA * sinA) + right * (sinA * s1);
		}
		float turn1 = TurnBetween(da, dir, s1);
		float turn2 = TurnBetween(dir, db, s2);
		if (turn1 + turn2 > 400)
			return -1;
		AddCurve(outPoints, c1, da, turn1, r, s1);
		vector leave = c1 - Vector(dir[2], 0, -dir[0]) * (r * s1);
		vector join = c2 - Vector(dir[2], 0, -dir[0]) * (r * s2);
		outPoints.Insert(leave);
		if (vector.DistanceXZ(leave, join) > 1)
			outPoints.Insert(join);
		AddCurve(outPoints, c2, dir, turn2, r, s2);
		outPoints.Insert(b);
		return (turn1 + turn2) * Math.DEG2RAD * r + vector.DistanceXZ(leave, join);
	}

	//! Degrees to turn from one direction to the other, to the right (side 1) or the left (-1), 0..360
	protected static float TurnBetween(vector from, vector to, int side)
	{
		float turn = (to.ToYaw() - from.ToYaw()) * side;
		while (turn < 0)
			turn = turn + 360;
		while (turn >= 359.5)
			turn = turn - 360;
		return Math.Max(turn, 0);
	}

	//! The points inside a curve about c that begins in direction d
	protected static void AddCurve(notnull array<vector> points, vector c, vector d, float turn, float r, int side)
	{
		int steps = Math.Ceil(turn * Math.DEG2RAD * r / 4);
		float yaw = d.ToYaw();
		for (int i = 1; i < steps; i++)
		{
			float h = (yaw + turn * side * i / steps) * Math.DEG2RAD;
			points.Insert(c - Vector(Math.Cos(h), 0, -Math.Sin(h)) * (r * side));
		}
	}

	//! The path ends on a runway's line-up node coming the wrong way along that runway: turn round there across its
	//! width, so the aircraft stands in the takeoff direction
	protected void AddLineupTurn(R3D_AirfieldData af, string node, notnull array<vector> path)
	{
		float turnR = m_fGroundTurnRadius;
		if (turnR <= 0)
			turnR = LINEUP_TURN_RADIUS;
		if (path.IsEmpty() || !af.m_aSpots)
			return;
		R3D_AirfieldRunway rwy;
		foreach (R3D_AirfieldSpot spot : af.m_aSpots)
		{
			if (spot.m_eType == R3D_EAirfieldSpot.RUNWAY_HOLD && spot.m_sNode == node)
				rwy = af.FindRunway(spot.m_sRunway);
		}
		if (!rwy)
			return;
		vector c = path[path.Count() - 1];
		c[1] = 0;
		vector from = GetOwner().GetOrigin();	// (one point only: straight from where it stands)
		if (path.Count() > 1)
			from = path[path.Count() - 2];
		from[1] = 0;
		vector dir = -rwy.GetDir();	// the way it comes in
		if (vector.Dot((c - from).Normalized(), dir) < 0.8 || vector.Distance(from, c) < 70 || !rwy.Contains(from))
			return;
		float r = Math.Min(turnR, EndTurnFitRadius(rwy.m_fWidth * 0.5 - m_fGroundTurnClearance));
		if (r < turnR * m_fGroundMinRadiusFrac)
			return;
		// and room beyond it along the runway
		if (!rwy.Contains(c + dir * (r + m_fWheelbase + m_fGroundTurnClearance)))
			return;
		path.RemoveOrdered(path.Count() - 1);
		AddHalfTurn(path, c, dir, r);
	}

	//! Over to the right edge of the runway, then a half circle to the left about c (on the centreline), back onto the
	//! centreline facing the other way. dir: the way it comes in
	protected void AddHalfTurn(notnull array<vector> path, vector c, vector dir, float r)
	{
		vector right = Vector(dir[2], 0, -dir[0]);
		path.Insert(c - dir * 60);
		path.Insert(c - dir * 30 + right * r * 0.6);
		vector start = c + right * r;
		path.Insert(start);
		vector rad = start - c;
		float a0 = Math.Atan2(rad[2], rad[0]);
		int steps = Math.Max(4, Math.Ceil(r * Math.PI / 5));
		for (int i = 1; i <= steps; i++)
		{
			float ang = a0 + Math.PI * i / steps;	// a left turn runs anticlockwise seen from above (x east, z north)
			path.Insert(Vector(c[0] + Math.Cos(ang) * r, 0, c[2] + Math.Sin(ang) * r));
		}
		path.Insert(c - dir * 30);
	}

	//! The path's first leg (of more than 5 m) runs back past the tail
	protected bool LeadsBack(notnull array<vector> path, vector pos, vector fwd)
	{
		fwd[1] = 0;
		fwd.Normalize();
		foreach (vector p : path)
		{
			vector d = p - pos;
			d[1] = 0;
			if (d.Length() > 5)
				return vector.Dot(d.Normalized(), fwd) < -0.5;
		}
		return false;
	}

	//! A half circle to this side (1 right, -1 left) from where the aircraft stands is paved under every wheel
	protected bool IsTurnPaved(R3D_AirfieldData af, float side)
	{
		if (!af || !af.HasPavedAreas())
			return false;
		vector here = GetOwner().GetOrigin();
		here[1] = 0;
		vector nose = GetOwner().GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		vector toCentre = Vector(nose[2], 0, -nose[0]) * side;
		vector centre = here + toCentre * m_fGroundTurnRadius;
		// the widest wheel circle: the half track across, the wheelbase fore/aft (the nose wheel)
		float across = m_fGroundTurnRadius + m_fGroundHalfTrack;
		float outer = Math.Sqrt(across * across + m_fWheelbase * m_fWheelbase) + m_fGroundTurnClearance;
		float inner = Math.Max(m_fGroundTurnRadius - m_fGroundHalfTrack, 0);
		for (int deg = 0; deg <= 180; deg += 15)
		{
			float ang = deg * Math.DEG2RAD;
			vector spoke = nose * Math.Sin(ang) - toCentre * Math.Cos(ang);
			if (!af.IsPaved(centre + spoke * outer) || !af.IsPaved(centre + spoke * inner))
				return false;
		}
		return true;
	}

	//! After the landing now flown: taxi on to an airfield node as the rollout slows to taxi speed, without stopping
	//! on the runway first (authority; null clears it)
	void SetTaxiAfterLanding(R3D_AirfieldData airfield, string node)
	{
		if (!IsAuthority())
			return;
		m_NextTaxiAirfield = airfield;
		m_sNextTaxiNode = node;
		m_bExitMissed = false;
	}

	//! After the taxi now driven: take off on this runway, turning onto it from the last stretch of the taxi without
	//! stopping before the line-up (authority; null clears it)
	void SetTakeoffAfterTaxi(R3D_AirfieldRunway runway)
	{
		if (!IsAuthority())
			return;
		if (m_EndTurnAirfield)
		{
			m_EndTurnTakeoff = runway;	// turning at the runway's end: for after the taxi that follows it
			return;
		}
		m_NextTakeoffRunway = runway;
	}

	//! Authority: start a queued taxi after the landing; false if there is none (or no way there)
	protected bool StartQueuedTaxi()
	{
		if (!m_NextTaxiAirfield)
			return false;
		R3D_AirfieldData af = m_NextTaxiAirfield;
		string node = m_sNextTaxiNode;
		R3D_AirfieldRunway thenTakeoff = m_NextTakeoffRunway;	// a takeoff queued behind this taxi stays queued
		m_NextTaxiAirfield = null;
		if (!R3D_PlannedFlight.CanTaxiTo(GetOwner(), node))
			return false;
		bool missed;
		if (TaxiByTurnoff(af, node, missed))
		{
			m_NextTakeoffRunway = thenTakeoff;
			return true;
		}
		if (RunwayEndTurnIfMissed(af, node, thenTakeoff, missed))
			return true;
		// an exit just ahead it is still too fast for: brake straight on and look again, no swerve into it
		// (also once it has rolled past that exit)
		if (missed)
			m_bExitMissed = true;
		// ... and before any way that leads back
		array<vector> way = {};
		vector here = GetOwner().GetOrigin();
		vector ahead = GetOwner().GetTransformAxis(2);
		if (m_eMode == R3D_EAutopilotMode.LAND && !m_bExitMissed && af.FindTaxiPath(here, ahead, node, way, GetSpan()) && LeadsBack(way, here, ahead))
			m_bExitMissed = true;
		if (m_bExitMissed && m_eMode == R3D_EAutopilotMode.LAND && GetOwner().GetPhysics().GetVelocity().Length() > RETRY_EXIT_MS)
		{
			m_fNextExitLook = GetOwner().GetWorld().GetWorldTime() + 250;
			m_NextTaxiAirfield = af;
			return true;
		}
		if (EngageTaxiTo(af, node))
		{
			m_NextTakeoffRunway = thenTakeoff;
			return true;
		}
		Print(string.Format("R3D_AutopilotComponent: no taxi path to %1 after the landing", node), LogLevel.WARNING);
		return false;
	}

	//! Authority: the taxi now driven leaves the runway by one of its set turnoffs (nothing to add to the way off)
	bool IsTaxiByTurnoff()
	{
		return m_eMode == R3D_EAutopilotMode.TAXI && m_bTaxiByTurnoff;
	}

	//! Authority: turning back on the runway after the landing, with the taxi to the queued node to follow by itself
	bool IsTurningBackOnRunway()
	{
		return m_eMode == R3D_EAutopilotMode.TAXI && m_EndTurnAirfield != null;
	}

	//! Authority, just landed with a taxi queued: leave the runway by its primary turnoff, or by the secondary one when
	//! the primary is behind or too close to slow down for. False if the runway has none set or none can be made
	//! (missed: one is too close or just passed: do not try it, carry on to the runway's end).
	protected bool TaxiByTurnoff(R3D_AirfieldData af, string node, out bool missed)
	{
		missed = false;
		R3D_AirfieldRunway rwy = af.FindRunwayAt(m_vRwyThreshold, m_fRwyHeading);
		if (!rwy)
			return false;
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		float ms = owner.GetPhysics().GetVelocity().Length();
		float turnMs = TurnSpeed(90) / 3.6;
		float minAhead = 10 + Math.Max(ms * ms - turnMs * turnMs, 0) / (2 * TURNOFF_DECEL);
		array<string> turnoffs = {};
		turnoffs.Insert(rwy.m_sPrimaryTurnoff);
		turnoffs.Insert(rwy.m_sSecondaryTurnoff);
		array<vector> path = {};
		foreach (int i, string turnoff : turnoffs)
		{
			string miss;
			if (R3D_TestSwitch.IsOn("r3dMissTurnoff") && (i == 0 || (R3D_TestSwitch.Get("r3dMissTurnoff", miss) && miss == "2")))
			{
				missed = true;	// test hook: as if it had just rolled past the primary one (value 2: both)
				continue;
			}
			bool tooClose;
			if (!af.FindTurnoffPath(rwy, turnoff, pos, minAhead, node, path, tooClose, GetSpan()))
			{
				missed = missed || tooClose;
				continue;
			}
			DrivePathTo(af, node, path);
			m_bTaxiByTurnoff = true;
			string which = "primary";
			if (i > 0)
				which = "secondary";
			Print(string.Format("R3D_AutopilotComponent: leaving runway %1 by its %2 turnoff (%3), then to %4", rwy.m_sName, which, turnoff, node), LogLevel.NORMAL);
			return true;
		}
		// none set, or none that can be made: any other one ahead that leads there and fits, rather than turning back
		string exit;
		if (!R3D_TestSwitch.IsOn("r3dMissTurnoff") && af.FindExitPath(rwy, pos, minAhead, node, GetSpan(), path, exit))
		{
			DrivePathTo(af, node, path);
			m_bTaxiByTurnoff = true;
			Print(string.Format("R3D_AutopilotComponent: leaving runway %1 at %2, the best way ahead to %3 (span %4 m)", rwy.m_sName, exit, node, Math.Round(GetSpan() * 10) / 10), LogLevel.NORMAL);
			return true;
		}
		// one just ahead that it can no longer slow down for: on to the runway's end, not a late swerve into it
		array<vector> late = {};
		if (af.FindExitPath(rwy, pos, 0, node, GetSpan(), late, exit))
			missed = true;
		return false;
	}

	//! Authority, just landed with a taxi queued: if the way to the node lies behind (it rolled past the last turnoff),
	//! roll on along the centreline and turn round at the runway's end across its width, not on the spot where it
	//! stopped (a wheel on the grass on a narrow runway). The taxi to the node is a second path once that turn is done:
	//! one path doubling back along the runway would be picked up part-way. True if the roll-on was engaged.
	//! missed: a turnoff just ahead cannot be made any more, so turn at the end although the way seems to lie ahead.
	protected bool RunwayEndTurnIfMissed(R3D_AirfieldData af, string node, R3D_AirfieldRunway thenTakeoff, bool missed = false)
	{
		float turnR = m_fGroundTurnRadius;
		string cli;
		if (turnR <= 0 && R3D_TestSwitch.Get("r3dGroundTurnRadius", cli))
			turnR = cli.ToFloat();	// test hook: the radius for an aircraft that has none set
		if (turnR <= 0 || m_fRwyWidth <= 0 || !af)
		{
			if (turnR > 0)
				Print(string.Format("R3D_AutopilotComponent: taxi after the landing: runway width %1, no turn at its end", m_fRwyWidth), LogLevel.NORMAL);
			return false;
		}
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		vector dir = Vector(Math.Sin(m_fRwyHeading * Math.DEG2RAD), 0, Math.Cos(m_fRwyHeading * Math.DEG2RAD));
		array<vector> way = {};
		if (!af.FindTaxiPath(pos, dir, node, way, GetSpan()))
			return false;
		// the way doubles back while still on the runway (it may first run ahead to a runway node and turn there, on
		// the spot)
		vector thr = m_vRwyThreshold;
		thr[1] = 0;
		vector rightR = Vector(dir[2], 0, -dir[0]);
		float worst = 1;
		vector at = pos;
		at[1] = 0;
		foreach (vector q : way)
		{
			vector qq = q;
			qq[1] = 0;
			vector d = qq - at;
			if (d.Length() > 5)
			{
				worst = Math.Min(worst, vector.Dot(d.Normalized(), dir));
				at = qq;
			}
			float qa = vector.Dot(qq - thr, dir);
			if (qa < 0 || qa > m_fRwyLength || Math.AbsFloat(vector.Dot(qq - thr, rightR)) > m_fRwyWidth * 0.5)
				break;	// off the runway: the rest is taxiways
		}
		if (worst > -0.3 && !missed)
		{
			Print(string.Format("R3D_AutopilotComponent: taxi after the landing: the way to %1 does not double back on the runway (%2)", node, worst), LogLevel.NORMAL);
			return false;	// the way off is ahead (a turnoff, or the far end's taxiway)
		}
		vector p0 = pos;
		p0[1] = 0;
		float along = vector.Dot(p0 - thr, dir);
		float r = turnR;
		float endRoom = Math.Max(m_fWheelbase + m_fGroundTurnClearance + 5, 15);	// past the circle, for the nose wheel
		float centreAlong = m_fRwyLength - endRoom - r;
		// the circle's path swings r either side of the centreline, and each wheel sweeps a circle of its own around the
		// same centre: sqrt((r + its offset across)^2 + its offset fore/aft^2). A runway narrower than the widest of
		// those plus the clearance gets a tighter circle (Everon: 40 m wide; a nominal 22 m radius, and then a
		// 16.5 m one sized on the half track alone, put a main wheel off the edge)
		float fitR = EndTurnFitRadius(m_fRwyWidth * 0.5 - m_fGroundTurnClearance);
		if (r > fitR && fitR >= turnR * m_fGroundMinRadiusFrac)
		{
			Print(string.Format("R3D_AutopilotComponent: taxi after the landing: runway %1 m wide, turn radius %2 m tightened to %3 m", m_fRwyWidth, r, Math.Round(fitR * 10) / 10), LogLevel.NORMAL);
			r = fitR;
			centreAlong = m_fRwyLength - endRoom - r;
		}
		// little runway left: as tight a circle as still brings its start 65 m ahead
		if (centreAlong < along + 65)
		{
			r = Math.Max(m_fRwyLength - endRoom - along - 65, turnR * m_fGroundMinRadiusFrac);
			centreAlong = m_fRwyLength - endRoom - r;
		}
		if (r > fitR || centreAlong < along + 65)	// 60 m before the circle's centre the path moves to the runway's side
		{
			Print(string.Format("R3D_AutopilotComponent: taxi after the landing: no turn at the runway's end (radius %1 m, %2 m along of %3)", r, Math.Round(along), m_fRwyLength), LogLevel.NORMAL);
			return false;	// the turning circle does not fit the runway, or too near the end already: straight to the node
		}
		// no need to roll on to the very end: turn as soon as there is room to slow down and move to the runway's side
		// (never short of a turnoff still ahead that it cannot take from here: the turn must come out before it, else it
		// overshoots that one too and turns round again)
		float turnAt = along + END_TURN_AHEAD;
		R3D_AirfieldRunway landRwy = af.FindRunwayAt(m_vRwyThreshold, m_fRwyHeading);
		if (landRwy)
		{
			array<string> exits = {landRwy.m_sPrimaryTurnoff, landRwy.m_sSecondaryTurnoff};
			foreach (string exit : exits)
			{
				if (af.FindNode(exit) < 0)
					continue;
				vector ep = af.GetNodePosition(exit);
				ep[1] = 0;
				float exitAlong = vector.Dot(ep - thr, dir);
				if (exitAlong > along)
					turnAt = Math.Max(turnAt, exitAlong + END_TURN_AHEAD);
			}
		}
		centreAlong = Math.Min(centreAlong, turnAt);
		// a circle tightened for a narrow runway is run wide on its far (left) side: move it to the right, into the
		// clearance there (none on a runway wide enough for the normal radius)
		vector c = thr + dir * centreAlong + rightR * (m_fGroundTurnClearance * Math.Min(END_TURN_SHIFT * Math.Max(turnR - r, 0) / turnR, 1));
		array<vector> path = {};
		for (float a = along + 40; a < centreAlong - 60; a += 40)
			path.Insert(thr + dir * a);
		AddHalfTurn(path, c, dir, r);
		EngageTaxi(path);	// (clears the queue)
		m_EndTurnAirfield = af;
		m_sEndTurnNode = node;
		m_EndTurnTakeoff = thenTakeoff;
		Print(string.Format("R3D_AutopilotComponent: rolled past the last turnoff (%1 m along the runway): turning at its end, radius %2 m, then to %3", Math.Round(along), r, node), LogLevel.NORMAL);
		return true;
	}

	//! The largest runway-end turn radius whose wheel circles all stay within halfRoom of the centreline: each wheel on
	//! the ground (offset x across, z fore/aft of the origin, which follows the path) sweeps sqrt((r + |x|)^2 + z^2).
	//! No wheels: m_fGroundHalfTrack across, none fore/aft. Below 0: no circle fits.
	protected float EndTurnFitRadius(float halfRoom)
	{
		IEntity owner = GetOwner();
		VehicleWheeledSimulation ws = VehicleWheeledSimulation.Cast(owner.FindComponent(VehicleWheeledSimulation));
		float best = halfRoom - m_fGroundHalfTrack;
		bool any;
		if (ws)
		{
			for (int w = 0; w < ws.WheelCount(); w++)
			{
				// on the ground: where it touches; in the air (a wheel still up just after touchdown): the wheel's own
				// position, which is good across and fore/aft (only its height is off, see ADM_FixedWingSimulation)
				vector l;
				if (ws.WheelHasContact(w))
					l = owner.CoordToLocal(ws.WheelGetContactPosition(w));
				else
					l = ws.WheelGetPosition(w);
				float x = Math.AbsFloat(l[0]);	// either side: the path crosses the runway both ways
				float z = l[2];
				if (z * z >= halfRoom * halfRoom)
					return -1;	// this wheel alone is wider than the room: no circle fits
				float rw = Math.Sqrt(halfRoom * halfRoom - z * z) - x;
				if (!any || rw < best)
					best = rw;
				any = true;
			}
		}
		return best;
	}

	//! Authority, the turn at the runway's end done: the taxi to the node, with the points behind the nose dropped (no
	//! turn back to a point it has just passed). False if there was no such turn.
	override protected bool StartAfterEndTurn()
	{
		if (!m_EndTurnAirfield)
			return false;
		R3D_AirfieldData af = m_EndTurnAirfield;
		string node = m_sEndTurnNode;
		R3D_AirfieldRunway thenTakeoff = m_EndTurnTakeoff;
		m_EndTurnAirfield = null;
		m_EndTurnTakeoff = null;
		if (!R3D_PlannedFlight.CanTaxiTo(GetOwner(), node))
			return false;
		IEntity owner = GetOwner();
		vector pos = owner.GetOrigin();
		vector fwd = owner.GetTransformAxis(2);
		fwd[1] = 0;
		fwd.Normalize();
		array<vector> path = {};
		// a node ahead that it can reach on the paving; only without one the usual way, less the points behind the nose
		// (nor when it is all but standing on the node it wants: no tour of the airfield to come back to it)
		if (vector.DistanceXZ(af.GetNodePosition(node), pos) > 40 && af.FindTaxiPathFacing(pos, fwd, node, path, GetSpan()))
		{
			DrivePathTo(af, node, path);
			m_NextTakeoffRunway = thenTakeoff;
			return true;
		}
		if (!af.FindTaxiPath(pos, fwd, node, path, GetSpan()))
		{
			Print(string.Format("R3D_AutopilotComponent: no taxi path to %1 after the turn at the runway's end", node), LogLevel.WARNING);
			return false;
		}
		while (path.Count() > 1)
		{
			vector d = path[0] - pos;
			d[1] = 0;
			if (vector.Dot(d, fwd) >= 0)
				break;
			path.RemoveOrdered(0);
		}
		DrivePathTo(af, node, path);
		m_NextTakeoffRunway = thenTakeoff;
		return true;
	}

	//! Authority, every frame (whichever machine flies): hand a landing rollout on to its queued taxi below taxi speed,
	//! and a taxi on to its queued takeoff on its last stretch
	protected void UpdateQueued(IEntity owner)
	{
		TryReport();
		if (m_eMode != R3D_EAutopilotMode.LAND && m_eMode != R3D_EAutopilotMode.TAXI)
			return;
		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		vector pos = owner.GetOrigin();
		float kmh = ph.GetVelocity().Length() * 3.6;
		if (m_eMode == R3D_EAutopilotMode.LAND && m_NextTaxiAirfield)
		{
			float wheelAGL = pos[1] - Math.Max(owner.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) - m_fWheelHeight;
			if (wheelAGL < 1.5 && kmh < m_fTaxiSpeed + 15 && owner.GetWorld().GetWorldTime() >= m_fNextExitLook)
				StartQueuedTaxi();
		}
		else if (m_eMode == R3D_EAutopilotMode.TAXI && m_NextTakeoffRunway && !m_aTaxiPath.IsEmpty())
		{
			// (not while still coming the wrong way along the runway, with the turn round ahead)
			if (vector.DistanceXZ(pos, m_aTaxiPath[m_aTaxiPath.Count() - 1]) < TAKEOFF_HANDOVER && vector.Dot(owner.GetTransformAxis(2), m_NextTakeoffRunway.GetDir()) > -0.5)
				StartQueuedTakeoff();
		}
	}

	protected void StartTaxiLocal()
	{
		m_iTaxiSeqSeen = m_iTaxiSeq;
		vector here = GetOwner().GetOrigin();
		here[1] = 0;
		m_vTaxiFrom = here;
		m_iTaxiSeg = 0;
		// picked up part-way (another machine began it): carry on from the leg the aircraft is on, not back to the first
		// point. A leg counts when the aircraft is alongside it, within 30 m. Starting beside the path (a dump 29 m off
		// the taxiway, level with its first point) is not part-way: the leg must be at most half as far as that point,
		// or the aircraft skips the way out to the taxiway and cuts across the grass.
		// A fresh turn back to a nearby spot may start beyond its final straight.
		// Only recover a later segment after the aircraft has actually moved.
		bool resume = vector.DistanceXZ(here, m_vTaxiStart) > 3;
		float alongside = 30;
		if (!m_aTaxiPath.IsEmpty())
		{
			float toFirst = vector.DistanceXZ(here, TaxiPoint(0));
			if (toFirst > 15)
				alongside = Math.Min(alongside, toFirst * 0.5);
		}
		vector nose = GetOwner().GetTransformAxis(2);
		for (int i = 1; resume && i < m_aTaxiPath.Count(); i++)
		{
			vector a = TaxiPoint(i - 1);
			vector b = TaxiPoint(i);
			if (vector.Dot(b - a, nose) < 0)
				continue;	// runs the other way: not the leg it is on (a path that turns round and comes back past here)
			float t = SegmentParam(here, a, b);
			if (t <= 0 || t >= 1 || vector.DistanceXZ(here, a + (b - a) * t) > alongside)
				continue;
			m_iTaxiSeg = i;
			m_vTaxiFrom = a;
		}
		// already past the last point (within 30 m): on the last leg, where the taxi stops, not back to the start
		int last = m_aTaxiPath.Count() - 1;
		if (resume && last >= 1)
		{
			vector la = TaxiPoint(last - 1);
			vector lb = TaxiPoint(last);
			if (SegmentParam(here, la, lb) >= 1 && vector.DistanceXZ(here, lb) < 30)
			{
				m_iTaxiSeg = last;
				m_vTaxiFrom = la;
			}
		}
		m_iTaxiTurnSide = 0;
		if (m_iTaxiSeg == 0)
			m_iTaxiTurnSide = TurnRoundSide(here);
		m_bTaxiTurnedRound = m_iTaxiTurnSide != 0;
		m_bTaxiDone = false;
		m_bTaxiDoneSent = false;
		m_fTaxiThrottleTrim = m_fTaxiThrottleStart;
		m_fTaxiRemaining = 0;
		ArmEngineStartWait();
	}

	//! After turning round at the start of a taxi: the half circle ended a turning circle to the side of the first leg, so
	//! the corner onto the second leg is met from the side. Waiting for that corner swung a transport 28 m past the lane. The
	//! turn onto the second leg's line starts where an arc of m_fGroundTurnRadius from here would just end on it.
	//! True while on that arc, with its curvature (1/m, right positive)
	protected bool JoinSecondLeg(IEntity owner, vector here, out float curvature)
	{
		curvature = 0;
		if (m_aTaxiPath.Count() < 2 || m_iTaxiSeg > 1 || m_fGroundTurnRadius <= 0)
		{
			m_bTaxiTurnedRound = false;
			return false;
		}
		vector corner = TaxiPoint(0);
		vector d1 = corner - TaxiPoint(-1);
		vector d2 = TaxiPoint(1) - corner;
		d1[1] = 0;
		d2[1] = 0;
		float leg = d2.Length();
		if (d1.Length() < 5 || leg < 5)
		{
			m_bTaxiTurnedRound = false;
			return false;
		}
		d1.Normalize();
		d2.Normalize();
		vector rightOf2 = Vector(d2[2], 0, -d2[0]);
		int side = 1;	// the corner's: right 1
		if (vector.Dot(d2, Vector(d1[2], 0, -d1[0])) < 0)
			side = -1;
		vector nose = owner.GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		float off = vector.Dot(here - corner, rightOf2) * side;	// metres still on the near side of the second leg's line
		float turn = Math.Acos(Math.Clamp(vector.Dot(nose, d2), -1, 1));	// still to turn
		float ahead = vector.Dot(here - corner, d2);
		// the arc would end too far down the second leg: the ordinary way, round the corner
		if (ahead + off > leg - 10)
		{
			m_bTaxiTurnedRound = false;
			return false;
		}
		// turning round the other way (the side known to be paved): not before that is done
		if (m_iTaxiTurnSide != 0 && m_iTaxiTurnSide != side)
			return false;
		// on the line and along it, or across it: ordinary path following from here, on the second leg
		if ((turn < 0.15 && off < 3) || off < 0.3)
		{
			m_bTaxiTurnedRound = false;
			m_iTaxiSeg = Math.Max(m_iTaxiSeg, 1);
			m_iTaxiTurnSide = 0;
			return false;
		}
		// only moving toward the line, and turning the corner's way
		if (vector.Dot(nose, rightOf2) * side >= 0)
			return false;
		float reach = 1 - Math.Cos(turn);
		if (off > m_fGroundTurnRadius * reach)
			return false;
		curvature = side * reach / off;
		m_iTaxiTurnSide = 0;
		return true;
	}

	//! Starting a taxi with its first point behind the nose and a corner there: turn round the same way as that corner,
	//! so the half circle ends before the corner. Round the other way it ends beyond it, and the aircraft has to loop
	//! back (Everon dump, arrived from the north: onto the grass). 0: the nearer side, as usual (no such corner, or
	//! that half circle is not known to be all paved).
	protected int TurnRoundSide(vector here)
	{
		if (m_fGroundTurnRadius <= 0 || m_aTaxiPath.Count() < 2)
			return 0;
		vector nose = GetOwner().GetTransformAxis(2);
		nose[1] = 0;
		nose.Normalize();
		vector d1 = TaxiPoint(0) - here;
		vector d2 = TaxiPoint(1) - TaxiPoint(0);
		d1[1] = 0;
		d2[1] = 0;
		if (d1.Length() < 5 || d2.Length() < 5)
			return 0;
		d1.Normalize();
		d2.Normalize();
		float corner = vector.Dot(d2, Vector(d1[2], 0, -d1[0]));	// right: positive
		if (vector.Dot(nose, d1) > -0.5)
			return 0;
		int side = 1;
		if (corner < 0)
			side = -1;
		if (Math.AbsFloat(corner) < 0.5)
		{
			// no corner to go by: the nearer side
			side = 1;
			if (vector.Dot(d1, Vector(nose[2], 0, -nose[0])) < 0)
				side = -1;
		}
		R3D_AirfieldData af = R3D_Airfields.FindNearest(here);
		if (IsTurnPaved(af, side))
			return side;
		if (IsTurnPaved(af, -side))
			return -side;
		return 0;
	}

	//! Simulating owner (a client): the taxi reached its last point
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_TaxiDone(int taxiSeq)
	{
		HoldReport(R3D_EAutopilotMode.TAXI, taxiSeq);
	}

	//! TAXI: metres still to go along the path
	float GetTaxiRemaining()
	{
		return m_fTaxiRemaining;
	}

	//------------------------------------------------------------------------------------------------
	// Taxi

	//! Taxi: pure pursuit of a point ahead on the path with the nose wheel, throttle and brakes holding the taxi speed
	//! (slower into turns and toward the end), and a stop on the last point
	protected void TaxiFrame(IEntity owner, vector pos, float kmh, float roll, float timeSlice)
	{
		if (m_iTaxiSeqSeen != m_iTaxiSeq)
			StartTaxiLocal();
		int count = m_aTaxiPath.Count();
		if (count == 0)
			return;
		vector here = pos;
		here[1] = 0;

		// the segment being driven: from the previous point (or where the taxi began) to the next; passed its end, on
		// to the next one
		vector a, b;
		float t;
		while (true)
		{
			a = TaxiPoint(m_iTaxiSeg - 1);
			b = TaxiPoint(m_iTaxiSeg);
			t = SegmentParam(here, a, b);
			if (m_iTaxiSeg >= count - 1)
				break;
			// a hairpin counts as passed on reaching it: the aim point beyond it already lies back the other way, so the
			// aircraft turned round short of the corner's line and circled there for good
			if (t < 1 && (vector.DistanceXZ(here, b) > HAIRPIN_REACH || CornerAngle(m_iTaxiSeg) < 120))
				break;
			m_iTaxiSeg++;
		}
		vector onPath = a + (b - a) * Math.Clamp(t, 0, 1);
		// metres still to go: the rest of this segment, then the ones after it
		float remaining = vector.DistanceXZ(onPath, b);
		for (int i = m_iTaxiSeg + 1; i < count; i++)
			remaining += vector.DistanceXZ(TaxiPoint(i - 1), TaxiPoint(i));
		bool last = m_iTaxiSeg >= count - 1;
		bool past = last && t >= 1;
		if (past)
			remaining = vector.DistanceXZ(here, b);	// past the last point: how far from it (the stop reports this)
		m_fTaxiRemaining = remaining;

		// A short final straight needs steering nearly to the mark. Full braking ends pursuit.
		float stopRadius = m_fTaxiStopRadius;
		if (m_bPlaceTaxi)
			stopRadius = Math.Min(stopRadius, 0.5);

		// at the end (or past it): brakes, then hold with the parking brake and hand back
		if (m_bTaxiDone || remaining < stopRadius || past)
		{
			m_Input.SetPilotControls(0, 0, 0);
			m_Input.SetPilotThrust(0);
			m_fThrottle = 0;
			if (kmh > 1)
			{
				m_Input.SetPilotBrakes(1, false);
				return;
			}
			m_bTaxiDone = true;
			m_Input.SetPilotSteer(0);
			m_Input.SetPilotBrakes(1, true);
			if (IsAuthority())
			{
				if (!IsAtEndOf(R3D_EAutopilotMode.TAXI, here))
				{
					// stopped past the end, far beside it: no takeoff from there
					Print("R3D_AutopilotComponent: TAXI ended away from its place", LogLevel.WARNING);
					m_NextTakeoffRunway = null;
					m_NextTaxiAirfield = null;
				}
				if (!StartQueuedTakeoff())
					Disengage();
			}
			else if (MayReport(m_bTaxiDoneSent))
			{
				m_bTaxiDoneSent = true;
				Rpc(RpcAsk_TaxiDone, m_iTaxiSeqSeen);
			}
			return;
		}

		// engines still starting: wait on the parking brake with the power off
		if (!EnginesReady(owner.GetWorld().GetWorldTime() / 1000.0))
		{
			m_fThrottle = 0;
			m_fTaxiThrottleTrim = m_fTaxiThrottleStart;
			m_Input.SetPilotControls(0, 0, 0);
			m_Input.SetPilotThrust(0);
			m_Input.SetPilotSteer(0);
			m_Input.SetPilotBrakes(1, true);
			return;
		}

		// look-ahead point: further ahead the faster it goes, along the path (around the corners), never past its end
		float speed = kmh / 3.6;
		// at least a good part of the turning circle: a large aircraft that starts turning at the corner swings wide of it
		float look = Math.Clamp(speed * 2.5, Math.Clamp(m_fGroundTurnRadius * 0.6, 8, 14), 20);
		// At parking speed follow the last curve closely instead of aiming across it at the stop.
		if (m_bPlaceTaxi && remaining <= 70)
			look = Math.Min(look, 7);
		vector aim = PathAhead(onPath, look);
		// level with the aircraft: the path's points have height 0, which on high ground (Chernarus NW Airfield, 340 m) lies
		// behind the nose of an aircraft standing a degree or two nose up or down, and it held full steering lock
		aim[1] = owner.GetOrigin()[1];
		vector aimLocal = owner.CoordToLocal(aim);
		float alpha = Math.Atan2(aimLocal[0], aimLocal[2]);	// right of the nose: positive
		float dist = Math.Max(Math.Sqrt(aimLocal[0] * aimLocal[0] + aimLocal[2] * aimLocal[2]), 1);
		// a circle through the aim point (pure pursuit), turned into a nose wheel angle for the wheelbase
		float curvature = 2 * Math.Sin(alpha) / dist;
		float wheelAngle = Math.Atan2(curvature * m_fWheelbase, 1) * Math.RAD2DEG;
		if (aimLocal[2] < 0)
		{
			// aim behind: full lock toward it
			wheelAngle = 90;
			if (aimLocal[0] < 0)
				wheelAngle = -90;
		}
		if (m_iTaxiTurnSide != 0)
		{
			// turning round to a chosen side, until the aim point has come round to the front on that side
			if (aimLocal[2] > 0 && aimLocal[0] * m_iTaxiTurnSide >= 0)
				m_iTaxiTurnSide = 0;
			else
				wheelAngle = 90 * m_iTaxiTurnSide;
		}
		float joinCurve;
		bool joining = m_bTaxiTurnedRound && JoinSecondLeg(owner, here, joinCurve);
		if (joining)
			wheelAngle = Math.Atan2(joinCurve * m_fWheelbase, 1) * Math.RAD2DEG;
		float maxAngle = 45;
		if (m_Controller && m_Controller.m_fMaxSteerAngle > 1)
			maxAngle = m_Controller.m_fMaxSteerAngle;
		float steer = Math.Clamp(wheelAngle / maxAngle, -1, 1);

		// speed: taxi speed on the straight, the turn speed into a corner, and slowing to stop on the last point
		// (scaled with the turn: a gentle bend at taxi speed, only a sharp corner at the turn speed)
		float want = Math.Min(m_fSpeed, TurnSpeed(Math.AbsFloat(alpha) * Math.RAD2DEG * 2));
		if (joining)
			want = Math.Min(want, TurnSpeed(90));
		if (!last)
		{
			// no faster than it can still brake to each corner ahead's speed in the path distance left to it (a taxi
			// taken over from a rollout at 35 km/h just before a turnoff cut its corner onto the grass); corners up to
			// 80 m ahead, past short segments too
			float toCorner = vector.DistanceXZ(onPath, b);
			for (int ci = m_iTaxiSeg; ci < m_aTaxiPath.Count() - 1 && toCorner < 80; ci++)
			{
				float cornerMs = TurnSpeed(CornerAngle(ci)) / 3.6;
				want = Math.Min(want, Math.Sqrt(cornerMs * cornerMs + 2 * TAXI_DECEL * Math.Max(toCorner - 10, 0)) * 3.6);
				toCorner += vector.DistanceXZ(TaxiPoint(ci), TaxiPoint(ci + 1));
			}
		}
		if (m_bPlaceTaxi && remaining < 80)
			want = Math.Min(want, m_fTaxiTurnSpeed);
		want = Math.Min(want, Math.Max(Math.Sqrt(2 * 0.6 * Math.Max(remaining - stopRadius * 0.5, 0)) * 3.6, 3));
		m_fTaxiWantKmh = want;

		float err = want - kmh;
		float throttle = 0;
		float brake = 0;
		if (err > -2)
		{
			m_fTaxiThrottleTrim = Math.Clamp(m_fTaxiThrottleTrim + err * 0.01 * timeSlice, 0, m_fTaxiMaxThrottle);
			throttle = Math.Clamp(m_fTaxiThrottleTrim + err * 0.04, 0, m_fTaxiMaxThrottle);
		}
		else
			brake = Math.Clamp((-err - 2) * 0.12, 0.1, 0.9);	// firmer: a rollout handed over at 30 km/h close to a turnoff still cut its corner
		m_fThrottle = Slew(m_fThrottle, throttle, timeSlice);

		float aileron = Math.Clamp(-roll * m_fRollGain, -m_fMaxAileron, m_fMaxAileron);
		m_Input.SetPilotControls(aileron * m_iRollRightSign, 0, steer * m_iYawRightSign);
		m_Input.SetPilotThrust(m_fThrottle);
		m_Input.SetPilotSteer(steer * m_iYawRightSign);
		m_Input.SetPilotBrakes(brake, false);
		m_Input.SetPilotFlaps(0, true);
	}

	//! TAXI path point i; -1 is where the taxi began
	protected vector TaxiPoint(int i)
	{
		if (i < 0)
			return m_vTaxiFrom;
		vector p = m_aTaxiPath[Math.Min(i, m_aTaxiPath.Count() - 1)];
		p[1] = 0;
		return p;
	}

	//! Where p lies along a -> b: 0 at a, 1 at b
	protected static float SegmentParam(vector p, vector a, vector b)
	{
		vector ab = b - a;
		ab[1] = 0;
		float len2 = ab[0] * ab[0] + ab[2] * ab[2];
		if (len2 < 0.01)
			return 1;
		vector ap = p - a;
		return (ap[0] * ab[0] + ap[2] * ab[2]) / len2;
	}

	//! Speed for a turn of this many degrees: taxi speed up to 25, the turn speed from 90
	protected float TurnSpeed(float turnDeg)
	{
		float k = Math.Clamp((turnDeg - 25) / 65, 0, 1);
		return m_fSpeed + (m_fTaxiTurnSpeed - m_fSpeed) * k;
	}

	//! The turn at the end of path segment i (into segment i + 1), degrees
	protected float CornerAngle(int i)
	{
		if (i + 1 >= m_aTaxiPath.Count())
			return 0;
		vector d1 = TaxiPoint(i) - TaxiPoint(i - 1);
		vector d2 = TaxiPoint(i + 1) - TaxiPoint(i);
		d1.Normalize();
		d2.Normalize();
		return Math.Acos(Math.Clamp(vector.Dot(d1, d2), -1, 1)) * Math.RAD2DEG;
	}

	//! The point look metres further along the path from onPath (on the current segment), at most its last point
	protected vector PathAhead(vector onPath, float look)
	{
		vector from = onPath;
		for (int i = m_iTaxiSeg; i < m_aTaxiPath.Count(); i++)
		{
			vector to = TaxiPoint(i);
			float d = vector.DistanceXZ(from, to);
			if (d >= look)
			{
				vector dir = to - from;
				dir[1] = 0;
				dir.Normalize();
				return from + dir * look;
			}
			look -= d;
			from = to;
		}
		// beyond the end: carry on along the last segment, so the nose stays on its line while it stops
		vector lastDir = TaxiPoint(m_aTaxiPath.Count() - 1) - TaxiPoint(m_aTaxiPath.Count() - 2);
		lastDir[1] = 0;
		lastDir.Normalize();
		return from + lastDir * Math.Max(look, 5);
	}
}
