//! A runway in one landing / takeoff direction (a strip used both ways is two of these, one per end)
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_AirfieldRunway
{
	[Attribute("07", UIWidgets.EditBox, "Runway name (its heading in tens of degrees: 07, 25)")]
	string m_sName;

	[Attribute("0 0 0", UIWidgets.EditBox, "Threshold: where the usable runway starts in this direction, on the centreline (height is ignored: the ground there is used)", params: "inf inf 0 purpose=coords space=world")]
	vector m_vThreshold;

	[Attribute("0", UIWidgets.EditBox, "Direction of travel from the threshold, degrees (landing and takeoff)")]
	float m_fHeading;

	[Attribute("1000", UIWidgets.EditBox, "Usable length from the threshold, metres")]
	float m_fLength;

	[Attribute("40", UIWidgets.EditBox, "Paved width, metres")]
	float m_fWidth;

	[Attribute("1", UIWidgets.CheckBox, "Aircraft land in this direction")]
	bool m_bLanding;

	[Attribute("1", UIWidgets.CheckBox, "Aircraft take off in this direction")]
	bool m_bTakeoff;

	[Attribute("0", UIWidgets.EditBox, "Touchdown aim point, metres past the threshold (0: the aircraft's own)")]
	float m_fTouchdownAlong;

	[Attribute("", UIWidgets.EditBox, "Primary turnoff after landing in this direction: the taxi node on the centreline where it leaves the runway. Empty: the taxi network decides")]
	string m_sPrimaryTurnoff;

	[Attribute("", UIWidgets.EditBox, "Secondary turnoff: taken when the aircraft rolls past the primary one, or is too fast to make it. Past both it turns round at the runway's end")]
	string m_sSecondaryTurnoff;

	//! Unit vector along the runway (direction of travel), horizontal
	vector GetDir()
	{
		float h = m_fHeading * Math.DEG2RAD;
		return Vector(Math.Sin(h), 0, Math.Cos(h));
	}

	//! Threshold with its height set to the ground there
	vector GetThreshold(BaseWorld world)
	{
		vector t = m_vThreshold;
		if (world)
			t[1] = world.GetSurfaceY(t[0], t[2]);
		return t;
	}

	//! Point on the runway: along metres past the threshold, left metres left of the centreline (height 0)
	vector GetPoint(float along, float left = 0)
	{
		vector dir = GetDir();
		vector leftDir = Vector(-dir[2], 0, dir[0]);
		vector p = m_vThreshold + dir * along + leftDir * left;
		p[1] = 0;
		return p;
	}

	//! Metres past the threshold along the centreline, and to the right of it, of a world position
	void ToRunway(vector pos, out float along, out float right)
	{
		vector dir = GetDir();
		vector rel = pos - m_vThreshold;
		rel[1] = 0;
		along = vector.Dot(rel, dir);
		right = vector.Dot(rel, Vector(dir[2], 0, -dir[0]));
	}

	//! A position is on the paved runway
	bool Contains(vector pos)
	{
		float along, right;
		ToRunway(pos, along, right);
		return along >= 0 && along <= m_fLength && Math.AbsFloat(right) <= m_fWidth * 0.5;
	}
}

//! A point of the airfield's taxi network, linked by name to the points an aircraft can taxi to straight from it
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_AirfieldTaxiNode
{
	[Attribute("", UIWidgets.EditBox, "Unique name")]
	string m_sName;

	[Attribute("0 0 0", UIWidgets.EditBox, "Position on the taxiway or runway centreline (height is ignored)", params: "inf inf 0 purpose=coords space=world")]
	vector m_vPosition;

	[Attribute(UIWidgets.EditBox, desc: "Points reachable in a straight line from here (links work both ways, so naming one end is enough)")]
	ref array<string> m_aLinks;

	R3D_PlannedFlight m_PlaceOwner;
	bool m_bPlace;	//!< added by R3D_AirfieldData.AddPlace: an aircraft may stand there, so only that aircraft's way leads over it
}

enum R3D_EAirfieldSpot
{
	PARKING,		//!< where aircraft park
	SUPPLY_DUMP,	//!< where a supply flight stops to offload
	RUNWAY_HOLD		//!< lined up on a runway, ready for takeoff (m_sRunway)
}

//! A named place on the airfield, at a taxi node
[BaseContainerProps(), BaseContainerCustomTitleField("m_sName")]
class R3D_AirfieldSpot
{
	[Attribute("", UIWidgets.EditBox, "Name")]
	string m_sName;

	[Attribute("0", UIWidgets.ComboBox, "What it is for", "", ParamEnumArray.FromEnum(R3D_EAirfieldSpot))]
	R3D_EAirfieldSpot m_eType;

	[Attribute("", UIWidgets.EditBox, "Taxi node the aircraft stops on")]
	string m_sNode;

	[Attribute("", UIWidgets.EditBox, "RUNWAY_HOLD: the runway (name) it lines up on")]
	string m_sRunway;

	[Attribute("-1", UIWidgets.EditBox, "Nose heading when parked, degrees (-1: as it arrives). The aircraft comes in along the apron and turns onto it, so the way out is ahead of it")]
	float m_fHeading;

	[Attribute("16", UIWidgets.EditBox, "With a heading: free tarmac behind the spot for that turn, metres (the turn's radius plus 4)")]
	float m_fTurnRoom;

	bool m_bPlace;
	R3D_PlannedFlight m_PlaceOwner;
}

//! One airfield: its runways, taxi network and named spots. One .conf per airfield, listed in R3D_Airfields.conf.
[BaseContainerProps()]
class R3D_AirfieldPavedArea
{
	[Attribute(desc: "Outline points, world (height ignored)")]
	ref array<vector> m_aOutline;
}

[BaseContainerProps()]
class R3D_AirfieldPavedLane
{
	[Attribute("0 0 0", UIWidgets.EditBox, "One end of the centreline, world")]
	vector m_vA;

	[Attribute("0 0 0", UIWidgets.EditBox, "Other end, world")]
	vector m_vB;

	[Attribute("20", UIWidgets.EditBox, "Paved width, metres")]
	float m_fWidth;
}

//! A taxiway between two linked nodes that only aircraft up to a wing span fit through (buildings, trees beside it)
[BaseContainerProps()]
class R3D_AirfieldTaxiLimit
{
	[Attribute("", UIWidgets.EditBox, "One end (taxi node)")]
	string m_sA;

	[Attribute("", UIWidgets.EditBox, "Other end (taxi node)")]
	string m_sB;

	[Attribute("20", UIWidgets.EditBox, "Widest wing span that fits, metres")]
	float m_fMaxSpan;
}

[BaseContainerProps(configRoot: true)]
class R3D_AirfieldData
{
	[Attribute("", UIWidgets.EditBox, "Airfield name")]
	string m_sName;

	[Attribute(UIWidgets.EditBox, desc: "The airfield is used in worlds whose file path contains one of these (case ignored), e.g. Arland")]
	ref array<string> m_aWorlds;

	[Attribute()]
	ref array<ref R3D_AirfieldRunway> m_aRunways;

	[Attribute()]
	ref array<ref R3D_AirfieldTaxiNode> m_aTaxiNodes;

	[Attribute()]
	ref array<ref R3D_AirfieldSpot> m_aSpots;

	[Attribute("300", UIWidgets.EditBox, "Circuit height above the runway, metres")]
	float m_fPatternHeight;

	//! Metres on a runway count this many times over in the choice of a taxi route, so it keeps to the taxiways
	static const float RUNWAY_COST = 2;

	//! A taxi joins the network at the nearest node or one at most this much further away (one ahead of the nose)
	static const float JOIN_SLACK = 160;

	// paved ground (built from markers, or saved in the config by ToConfigText): outlines (runways, aprons) and lanes
	// (taxilanes, turnoffs). Taxi routes keep to it.
	[Attribute(desc: "Paved outlines (runways, aprons), world XZ")]
	ref array<ref R3D_AirfieldPavedArea> m_aPaved;

	[Attribute(desc: "Paved lanes (taxilanes, turnoffs): centreline segments with their width")]
	ref array<ref R3D_AirfieldPavedLane> m_aLanes;

	[Attribute(desc: "Taxiways too narrow for wide aircraft: a link not listed here fits every aircraft")]
	ref array<ref R3D_AirfieldTaxiLimit> m_aTaxiLimits;

	void AddPavedArea(notnull array<vector> outline)
	{
		if (!m_aPaved)
			m_aPaved = {};
		R3D_AirfieldPavedArea area = new R3D_AirfieldPavedArea();
		area.m_aOutline = {};
		area.m_aOutline.Copy(outline);
		m_aPaved.Insert(area);
	}

	void AddPavedLane(vector a, vector b, float width)
	{
		if (!m_aLanes)
			m_aLanes = {};
		R3D_AirfieldPavedLane lane = new R3D_AirfieldPavedLane();
		lane.m_vA = a;
		lane.m_vB = b;
		lane.m_fWidth = width;
		m_aLanes.Insert(lane);
	}

	//! The airfield knows where its paved ground is (built from markers, or saved with them)
	bool HasPavedAreas()
	{
		return (m_aPaved && !m_aPaved.IsEmpty()) || (m_aLanes && !m_aLanes.IsEmpty());
	}

	//! A position is on the runway, an apron, or within a taxilane's or turnoff's width (with margin metres to spare)
	bool IsPaved(vector pos, float margin = 0)
	{
		if (m_aPaved)
		{
			foreach (R3D_AirfieldPavedArea area : m_aPaved)
			{
				if (area && area.m_aOutline && area.m_aOutline.Count() >= 3 && InsideXZ(pos, area.m_aOutline))
					return true;
			}
		}
		if (m_aLanes)
		{
			foreach (R3D_AirfieldPavedLane lane : m_aLanes)
			{
				if (lane && DistanceToSegmentXZ(pos, lane.m_vA, lane.m_vB) <= lane.m_fWidth * 0.5 + margin)
					return true;
			}
		}
		return false;
	}

	//! Every point of the straight line a-b (every 2 m) is paved
	bool IsPavedLine(vector a, vector b, float margin = 0)
	{
		float len = vector.DistanceXZ(a, b);
		int steps = Math.Max(1, Math.Ceil(len / 2));
		for (int i = 0; i <= steps; i++)
		{
			if (!IsPaved(a + (b - a) * (i * 1.0 / steps), margin))
				return false;
		}
		return true;
	}

	//! The same with room for the wheels: also this far to either side of the line
	bool IsPavedStrip(vector a, vector b, float halfWidth)
	{
		vector d = b - a;
		d[1] = 0;
		d.Normalize();
		vector side = Vector(d[2], 0, -d[0]) * halfWidth;
		return IsPavedLine(a, b) && IsPavedLine(a + side, b + side) && IsPavedLine(a - side, b - side);
	}

	static bool InsideXZ(vector p, notnull array<vector> poly)
	{
		bool inside;
		int n = poly.Count();
		int j = n - 1;
		for (int i = 0; i < n; i++)
		{
			vector a = poly[i];
			vector b = poly[j];
			if ((a[2] > p[2]) != (b[2] > p[2]) && p[0] < (b[0] - a[0]) * (p[2] - a[2]) / (b[2] - a[2]) + a[0])
				inside = !inside;
			j = i;
		}
		return inside;
	}

	static float DistanceToSegmentXZ(vector p, vector a, vector b)
	{
		vector ab = b - a;
		ab[1] = 0;
		vector ap = p - a;
		ap[1] = 0;
		float len2 = ab[0] * ab[0] + ab[2] * ab[2];
		float t = 0;
		if (len2 > 0.0001)
			t = Math.Clamp((ap[0] * ab[0] + ap[2] * ab[2]) / len2, 0, 1);
		vector d = ap - ab * t;
		return Math.Sqrt(d[0] * d[0] + d[2] * d[2]);
	}

	//------------------------------------------------------------------------------------------------
	R3D_AirfieldRunway FindRunway(string name)
	{
		if (!m_aRunways)
			return null;
		foreach (R3D_AirfieldRunway r : m_aRunways)
		{
			if (r.m_sName == name)
				return r;
		}
		return null;
	}

	//! The runway an aircraft is landing on, by its threshold and heading
	R3D_AirfieldRunway FindRunwayAt(vector threshold, float heading)
	{
		if (!m_aRunways)
			return null;
		foreach (R3D_AirfieldRunway r : m_aRunways)
		{
			vector dir = r.GetDir();
			vector h = Vector(Math.Sin(heading * Math.DEG2RAD), 0, Math.Cos(heading * Math.DEG2RAD));
			if (vector.DistanceXZ(r.m_vThreshold, threshold) < 20 && vector.Dot(dir, h) > 0.99)
				return r;
		}
		return null;
	}

	//! Taxi path off the runway after a landing, by one of its turnoffs: along the centreline to the turnoff, then
	//! through the network to the target node. False when the turnoff is not set, lies behind or closer than minAhead
	//! metres, or the way on from it leads back along the runway. tooClose: it is
	//! closer than that, or just passed.
	bool FindTurnoffPath(notnull R3D_AirfieldRunway runway, string turnoff, vector pos, float minAhead, string targetNode, notnull array<vector> path, out bool tooClose, float span = 0)
	{
		path.Clear();
		tooClose = false;
		if (turnoff.IsEmpty())
			return false;
		int n = FindNode(turnoff);
		if (n < 0)
		{
			Print(string.Format("R3D_AirfieldData: %1 runway %2: no taxi node %3 for its turnoff", m_sName, runway.m_sName, turnoff), LogLevel.WARNING);
			return false;
		}
		vector exitPos = m_aTaxiNodes[n].m_vPosition;
		exitPos[1] = 0;
		float exitAlong, posAlong, right;
		runway.ToRunway(exitPos, exitAlong, right);
		runway.ToRunway(pos, posAlong, right);
		float ahead = exitAlong - posAlong;
		if (ahead < -30)
			return false;	// well behind: the taxi network sees that too
		if (ahead < minAhead)
		{
			tooClose = true;
			return false;
		}
		vector dir = runway.GetDir();
		if (!FindTaxiPath(exitPos, dir, targetNode, path, span))
			return false;
		vector leg = path[0] - exitPos;
		leg[1] = 0;
		if (leg.Length() > 5)
		{
			if (vector.Dot(leg.Normalized(), dir) < -0.3)
			{
				path.Clear();
				return false;
			}
			path.InsertAt(exitPos, 0);
		}
		return true;
	}

	//! Taxi path off the runway after a landing, by whichever turnoff ahead gives the shortest way to the target node:
	//! any node on the runway from minAhead metres on, with a link off it that the wing span fits and that is not a turn
	//! back, and from there no way that uses the runway again. False: no turnoff ahead leads there. exitNode: the one
	//! taken; the path starts on it.
	bool FindExitPath(notnull R3D_AirfieldRunway runway, vector pos, float minAhead, string targetNode, float span, notnull array<vector> path, out string exitNode)
	{
		path.Clear();
		int target = FindNode(targetNode);
		if (target < 0 || runway.Contains(m_aTaxiNodes[target].m_vPosition))
			return false;
		int count = m_aTaxiNodes.Count();
		array<bool> onRunway = {};
		array<float> dist = {};
		array<int> next = {};
		array<bool> done = {};
		foreach (R3D_AirfieldTaxiNode n : m_aTaxiNodes)
		{
			onRunway.Insert(runway.Contains(n.m_vPosition));
			dist.Insert(1e12);
			next.Insert(-1);
			done.Insert(false);
		}
		dist[target] = 0;
		for (int step = 0; step < count; step++)
		{
			int best = -1;
			for (int c = 0; c < count; c++)
			{
				if (!done[c] && (best < 0 || dist[c] < dist[best]))
					best = c;
			}
			if (best < 0 || dist[best] >= 1e12)
				break;
			done[best] = true;
			if (m_aTaxiNodes[best].m_bPlace && best != target)
				continue;	// no way through an aircraft's own place
			for (int o = 0; o < count; o++)
			{
				if (done[o] || onRunway[o] || !Linked(best, o) || !LinkFits(best, o, span))
					continue;
				float d = dist[best] + vector.DistanceXZ(m_aTaxiNodes[best].m_vPosition, m_aTaxiNodes[o].m_vPosition);
				if (d < dist[o])
				{
					dist[o] = d;
					next[o] = best;
				}
			}
		}
		vector dir = runway.GetDir();
		float posAlong, right;
		runway.ToRunway(pos, posAlong, right);
		int exit = -1;
		int off = -1;
		float bestCost = 1e12;
		for (int e = 0; e < count; e++)
		{
			if (!onRunway[e] || m_aTaxiNodes[e].m_bPlace)
				continue;
			float along;
			runway.ToRunway(m_aTaxiNodes[e].m_vPosition, along, right);
			if (along - posAlong < minAhead)
				continue;
			for (int f = 0; f < count; f++)
			{
				if ((m_aTaxiNodes[f].m_bPlace && f != target) || onRunway[f] || dist[f] >= 1e12 || !Linked(e, f) || !LinkFits(e, f, span))
					continue;
				vector leg = m_aTaxiNodes[f].m_vPosition - m_aTaxiNodes[e].m_vPosition;
				leg[1] = 0;
				float cost = along - posAlong + leg.Length() + dist[f];
				if (cost >= bestCost || vector.Dot(leg.Normalized(), dir) < -0.5)
					continue;
				bestCost = cost;
				exit = e;
				off = f;
			}
		}
		if (exit < 0)
			return false;
		exitNode = m_aTaxiNodes[exit].m_sName;
		vector p = m_aTaxiNodes[exit].m_vPosition;
		p[1] = 0;
		path.Insert(p);
		while (off >= 0 && path.Count() <= count)
		{
			p = m_aTaxiNodes[off].m_vPosition;
			p[1] = 0;
			path.Insert(p);
			off = next[off];
		}
		return true;
	}

	bool IsOnRunway(vector pos)
	{
		if (!m_aRunways)
			return false;
		foreach (R3D_AirfieldRunway r : m_aRunways)
		{
			if (r.Contains(pos))
				return true;
		}
		return false;
	}

	//! The runway direction to take off in from here: the one whose line-up spot is the shortest taxi away, metres along
	//! a runway counted RUNWAY_COST times (no driving down the whole runway to turn round at its end). Null: none.
	R3D_AirfieldRunway FindTakeoffRunway(vector pos, vector forward, float span)
	{
		if (!m_aRunways || !m_aSpots)
			return null;
		R3D_AirfieldRunway best;
		float bestCost = 1e12;
		foreach (R3D_AirfieldRunway r : m_aRunways)
		{
			if (!r.m_bTakeoff)
				continue;
			R3D_AirfieldSpot hold = FindSpotOfType(R3D_EAirfieldSpot.RUNWAY_HOLD, r.m_sName);
			array<vector> path = {};
			if (!hold || !FindTaxiPath(pos, forward, hold.m_sNode, path, span))
				continue;
			float cost = 0;
			vector at = pos;
			foreach (vector p : path)
			{
				float d = vector.DistanceXZ(at, p);
				if (IsOnRunway(at) && IsOnRunway(p))
					d *= RUNWAY_COST;
				cost += d;
				at = p;
			}
			if (cost < bestCost)
			{
				bestCost = cost;
				best = r;
			}
		}
		return best;
	}

	//! The parking spot with a set nose heading on this node; null if there is none
	R3D_AirfieldSpot FindHeadingSpot(string node)
	{
		if (!m_aSpots)
			return null;
		foreach (R3D_AirfieldSpot s : m_aSpots)
		{
			if (s.m_sNode == node && s.m_fHeading >= 0)
				return s;
		}
		return null;
	}

	//! Standing still with the way out to the side: the point straight ahead at which to turn to target, as far on as the
	//! tarmac and maxRadius allow. False: no room for such a turn.
	bool FindTurnOut(vector pos, vector nose, vector target, float maxRadius, float halfWidth, out vector corner)
	{
		vector from = pos;
		from[1] = 0;
		vector to = target;
		to[1] = 0;
		vector d1 = nose;
		d1[1] = 0;
		d1.Normalize();
		for (float r = maxRadius; r >= ROUND_MIN; r -= 1)
		{
			corner = from + d1 * r;
			vector d2 = to - corner;
			float l2 = d2.Length();
			d2.Normalize();
			float turn = Math.Acos(Math.Clamp(vector.Dot(d1, d2), -1, 1));
			float tangent = r * Math.Tan(turn * 0.5);
			if (turn * Math.RAD2DEG > 140 || tangent > l2)
				continue;
			// moving the corner changes the turn a little, and with it where the corner belongs
			for (int i = 0; i < 6; i++)
			{
				corner = from + d1 * tangent;
				d2 = to - corner;
				l2 = d2.Length();
				d2.Normalize();
				turn = Math.Acos(Math.Clamp(vector.Dot(d1, d2), -1, 1));
				tangent = r * Math.Tan(Math.Min(turn, 2.6) * 0.5);
			}
			if (turn * Math.RAD2DEG > 140 || tangent > l2)
				continue;
			array<vector> arc = {};
			if (Arc(corner, d1, d2, turn, r, halfWidth, arc) && IsPavedStrip(corner + d2 * tangent, to, halfWidth))
				return true;
		}
		return false;
	}

	static const float ROUND_MAX = 45;		//!< largest corner radius
	static const float ROUND_MIN = 8;		//!< below this a corner stays a corner
	static const float ROUND_STEP = 4;		//!< metres between the points of a rounded corner

	//! Each corner of a taxi path turned into the widest arc whose wheels (halfWidth either side of the path) stay on the
	//! tarmac, so the aircraft rolls round it instead of slowing down to turn. Corners with no room stay as they are.
	//! keepFirst: leave the first corner (the aircraft turns round on the spot into the first leg)
	void RoundCorners(vector from, notnull array<vector> path, float halfWidth, bool keepFirst = false)
	{
		if (!HasPavedAreas() || path.Count() < 2)
			return;
		array<vector> result = {};
		vector a = from;
		a[1] = 0;
		for (int i = 0; i < path.Count() - 1; i++)
		{
			vector b = path[i];
			vector c = path[i + 1];
			b[1] = 0;
			c[1] = 0;
			vector d1 = b - a;
			vector d2 = c - b;
			float l1 = d1.Length();
			float l2 = d2.Length();
			d1.Normalize();
			d2.Normalize();
			float turn = Math.Acos(Math.Clamp(vector.Dot(d1, d2), -1, 1));
			float deg = turn * Math.RAD2DEG;
			bool rounded;
			if (deg > 10 && deg < 150 && (i > 0 || !keepFirst) && (l1 > 8 || l2 > 8))	// (short legs: an arc already)
			{
				// (the leg to the next corner is shared with it; the last one is left a stretch to straighten up on)
				float share = 0.5;
				if (i == path.Count() - 2)
					share = 0.85;
				float half = Math.Tan(turn * 0.5);
				for (float r = Math.Min(ROUND_MAX, Math.Min(l1, l2 * share) / half); r >= ROUND_MIN; r -= 1)
				{
					array<vector> arc = {};
					if (!Arc(b, d1, d2, turn, r, halfWidth, arc))
						continue;
					foreach (vector q : arc)
						result.Insert(q);
					a = arc[arc.Count() - 1];
					rounded = true;
					break;
				}
			}
			if (!rounded)
			{
				result.Insert(b);
				a = b;
			}
		}
		vector end = path[path.Count() - 1];
		end[1] = 0;
		result.Insert(end);
		path.Copy(result);
	}

	//! The arc of radius r that joins the leg into corner b (direction d1) to the one out of it (d2); false if it, or
	//! halfWidth metres either side of it, leaves the tarmac
	protected bool Arc(vector b, vector d1, vector d2, float turn, float r, float halfWidth, notnull array<vector> arc)
	{
		vector inward = Vector(d1[2], 0, -d1[0]);	// to the right of d1 ...
		if (vector.Dot(inward, d2) < 0)
			inward = -inward;	// ... or to the left: the side it turns to
		vector start = b - d1 * (r * Math.Tan(turn * 0.5));
		vector centre = start + inward * r;
		int steps = Math.Max(2, Math.Ceil(r * turn / ROUND_STEP));
		for (int i = 0; i <= steps; i++)
		{
			float ang = turn * i / steps;
			vector spoke = d1 * Math.Sin(ang) - inward * Math.Cos(ang);
			if (!IsPaved(centre + spoke * r) || !IsPaved(centre + spoke * (r + halfWidth)) || !IsPaved(centre + spoke * (r - halfWidth)))
				return false;
			arc.Insert(centre + spoke * r);
			// and between the points
			for (int k = 1; k < 4 && i < steps; k++)
			{
				ang = turn * (i + k * 0.25) / steps;
				spoke = d1 * Math.Sin(ang) - inward * Math.Cos(ang);
				if (!IsPaved(centre + spoke * (r + halfWidth)) || !IsPaved(centre + spoke * (r - halfWidth)))
					return false;
			}
		}
		return true;
	}

	R3D_AirfieldSpot FindSpot(string name)
	{
		if (!m_aSpots)
			return null;
		foreach (R3D_AirfieldSpot s : m_aSpots)
		{
			if (s.m_sName == name)
				return s;
		}
		return null;
	}

	//! First spot of a type (for a RUNWAY_HOLD, optionally on that runway)
	R3D_AirfieldSpot FindSpotOfType(R3D_EAirfieldSpot type, string runway = "")
	{
		if (!m_aSpots)
			return null;
		foreach (R3D_AirfieldSpot s : m_aSpots)
		{
			if (s.m_eType == type && (runway.IsEmpty() || s.m_sRunway == runway))
				return s;
		}
		return null;
	}

	static const float PLACE_REACH = 1500;	// maximum connector to a permanent taxi node, metres
	static const float PLACE_JOIN_SLACK = 60;	//!< a place is joined to nodes up to this much further away than its nearest one

	//! While the game runs: a place an aircraft stands on becomes a parking spot with a taxi node of this name, joined to the
	//! nodes near it (over the tarmac where there is any, off the runway where there is a choice). False: no taxi network.
	bool AddPlace(string name, vector pos, float heading, float span = 0, float turnRadius = 12, R3D_PlannedFlight flight = null)
	{
		if (!m_aTaxiNodes || m_aTaxiNodes.IsEmpty() || FindNode(name) >= 0 || FindSpot(name))
			return false;
		R3D_AirfieldTaxiNode place = new R3D_AirfieldTaxiNode();
		place.m_sName = name;
		place.m_vPosition = pos;
		place.m_bPlace = true;
		place.m_PlaceOwner = flight;
		place.m_aLinks = {};
		bool onRunway = IsOnRunway(pos);
		// first over the tarmac and off the runway, then with less asked of the way
		for (int pass = 0; pass < 4 && place.m_aLinks.IsEmpty(); pass++)
		{
			bool paved = pass == 0 || pass == 1;
			bool offRunway = !onRunway && (pass == 0 || pass == 2);
			if (paved && !HasPavedAreas())
				continue;
			float nearest = 1e12;
			array<float> dist = {};
			foreach (R3D_AirfieldTaxiNode n : m_aTaxiNodes)
			{
				float d = vector.DistanceXZ(n.m_vPosition, pos);
				if (n.m_bPlace || d >= PLACE_REACH || (offRunway && IsOnRunway(n.m_vPosition)) || (paved && !IsPavedLine(pos, n.m_vPosition)) || !JoinFits(pos, n.m_vPosition, span))
					d = 1e12;
				dist.Insert(d);
				nearest = Math.Min(nearest, d);
			}
			if (nearest >= 1e12)
				continue;
			foreach (int i, R3D_AirfieldTaxiNode near : m_aTaxiNodes)
			{
				// over the grass only the one way, the shortest
				if (dist[i] <= nearest || (paved && dist[i] <= nearest + PLACE_JOIN_SLACK))
					place.m_aLinks.Insert(near.m_sName);
			}
		}
		if (place.m_aLinks.IsEmpty())
			return false;
		m_aTaxiNodes.Insert(place);
		if (!m_aSpots)
			m_aSpots = {};
		R3D_AirfieldSpot spot = new R3D_AirfieldSpot();
		spot.m_sName = name;
		spot.m_bPlace = true;
		spot.m_PlaceOwner = flight;
		spot.m_eType = R3D_EAirfieldSpot.PARKING;
		spot.m_sNode = name;
		spot.m_fHeading = heading;
		if (spot.m_fHeading < 0)
			spot.m_fHeading = spot.m_fHeading + 360;
		spot.m_fTurnRoom = Math.Max(turnRadius, 12) + 4;
		m_aSpots.Insert(spot);
		return true;
	}

	bool OwnsPlace(string name, R3D_PlannedFlight flight)
	{
		int node = FindNode(name);
		R3D_AirfieldSpot spot = FindSpot(name);
		return node >= 0 && m_aTaxiNodes[node].m_bPlace && m_aTaxiNodes[node].m_PlaceOwner == flight
			&& spot && spot.m_bPlace && spot.m_PlaceOwner == flight;
	}

	void RemovePlace(string name, R3D_PlannedFlight flight = null)
	{
		if (!OwnsPlace(name, flight))
			return;
		m_aTaxiNodes.RemoveOrdered(FindNode(name));
		m_aSpots.RemoveItemOrdered(FindSpot(name));
	}

	int FindNode(string name)
	{
		if (!m_aTaxiNodes)
			return -1;
		foreach (int i, R3D_AirfieldTaxiNode n : m_aTaxiNodes)
		{
			if (n.m_sName == name)
				return i;
		}
		return -1;
	}

	vector GetNodePosition(string name)
	{
		int i = FindNode(name);
		if (i < 0)
			return vector.Zero;
		return m_aTaxiNodes[i].m_vPosition;
	}

	//! Taxi path that joins the network at a node ahead of the nose, reached straight over paved ground, and does not
	//! double back there: the shortest such way (an aircraft that has just turned back on the runway, with the nearest
	//! nodes behind it). False: there is none.
	bool FindTaxiPathFacing(vector from, vector forward, string targetNode, notnull array<vector> path, float span = 0)
	{
		path.Clear();
		if (!m_aTaxiNodes || !HasPavedAreas())
			return false;
		vector here = from;
		here[1] = 0;
		vector fwd = forward;
		fwd[1] = 0;
		fwd.Normalize();
		float best = 1e12;
		foreach (R3D_AirfieldTaxiNode n : m_aTaxiNodes)
		{
			vector join = n.m_vPosition;
			join[1] = 0;
			vector leg = join - here;
			float length = leg.Length();
			if ((n.m_bPlace && n.m_sName != targetNode) || length < 10 || vector.Dot(leg.Normalized(), fwd) < 0.7 || !IsPavedLine(here, join) || !JoinFits(here, join, span))
				continue;
			array<vector> way = {};
			if (n.m_sName != targetNode && !FindTaxiPath(join, leg, targetNode, way, span))
				continue;
			vector last = join;
			bool back;
			foreach (vector p : way)
			{
				vector d = p - last;
				d[1] = 0;
				float dl = d.Length();
				if (dl > 5 && last == join && vector.Dot(d.Normalized(), leg.Normalized()) < -0.5)
					back = true;
				length += dl;
				if (dl > 5)
					last = p;
			}
			if (back || length >= best)
				continue;
			best = length;
			path.Clear();
			path.Insert(join);
			foreach (vector q : way)
			{
				if (vector.DistanceXZ(q, path[path.Count() - 1]) > 1)
					path.Insert(q);
			}
		}
		return !path.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Taxi path to a node that starts ahead of the nose and does not come back past where the aircraft stands: the long
	//! way round, for an aircraft on the network (within 15 m of a node) that has no room to turn. False: no such way.
	bool FindTaxiPathAhead(vector from, vector forward, string targetNode, notnull array<vector> path, float span = 0)
	{
		path.Clear();
		if (!m_aTaxiNodes)
			return false;
		vector fwd = forward;
		fwd[1] = 0;
		fwd.Normalize();
		int at = -1;
		float atDist = 15;
		foreach (int i, R3D_AirfieldTaxiNode n : m_aTaxiNodes)
		{
			float d = vector.DistanceXZ(n.m_vPosition, from);
			if (d < atDist && (!n.m_bPlace || n.m_sName == targetNode))
			{
				atDist = d;
				at = i;
			}
		}
		if (at < 0)
			return false;
		vector here = m_aTaxiNodes[at].m_vPosition;
		float best = 1e12;
		foreach (int o, R3D_AirfieldTaxiNode next : m_aTaxiNodes)
		{
			if (o == at || !Linked(at, o) || !LinkFits(at, o, span) || (next.m_bPlace && next.m_sName != targetNode))
				continue;
			vector leg = next.m_vPosition - here;
			leg[1] = 0;
			if (leg.Length() < 1 || vector.Dot(leg.Normalized(), fwd) < 0.3)
				continue;
			array<vector> way = {};
			if (next.m_sName != targetNode && !FindTaxiPath(next.m_vPosition, leg, targetNode, way, span, m_aTaxiNodes[at].m_sName))
				continue;
			float length = leg.Length();
			vector last = next.m_vPosition;
			bool back;
			foreach (vector p : way)
			{
				if (DistanceToSegmentXZ(here, last, p) < 5)	// (smoothing may have dropped the node itself)
					back = true;
				length += vector.DistanceXZ(last, p);
				last = p;
			}
			if (back || length >= best)
				continue;
			best = length;
			path.Clear();
			vector first = next.m_vPosition;
			first[1] = 0;
			path.Insert(first);
			foreach (vector q : way)
			{
				if (vector.DistanceXZ(q, path[path.Count() - 1]) > 1)
					path.Insert(q);
			}
		}
		return !path.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	//! Taxi path from a position to a node: the nearby node to join at (one ahead of the nose costs less than one
	//! behind it, which would need a turn on the spot), then the shortest way through the network. The path is a list
	//! of points (height 0) ending on the target node; the aircraft's own position is not in it.
	//! span: the aircraft's wing span, for the taxiways with a limit (0: no limit applies)
	//! avoid: a node the way may not come through (unless it is the target)
	bool FindTaxiPath(vector from, vector forward, string targetNode, notnull array<vector> path, float span = 0, string avoid = "")
	{
		path.Clear();
		int target = FindNode(targetNode);
		if (target < 0 || !m_aTaxiNodes)
			return false;
		int count = m_aTaxiNodes.Count();

		// shortest distance from every node to the target (Dijkstra over the links, both ways)
		array<float> dist = {};
		array<int> next = {};
		array<bool> done = {};
		for (int i = 0; i < count; i++)
		{
			dist.Insert(1e12);
			next.Insert(-1);
			done.Insert(false);
		}
		dist[target] = 0;
		array<bool> onRunway = {};
		foreach (R3D_AirfieldTaxiNode rn : m_aTaxiNodes)
			onRunway.Insert(IsOnRunway(rn.m_vPosition));
		int avoided = -1;
		if (!avoid.IsEmpty() && avoid != targetNode)
			avoided = FindNode(avoid);
		for (int step = 0; step < count; step++)
		{
			int best = -1;
			for (int c = 0; c < count; c++)
			{
				if (!done[c] && (best < 0 || dist[c] < dist[best]))
					best = c;
			}
			if (best < 0 || dist[best] >= 1e12)
				break;
			done[best] = true;
			if (m_aTaxiNodes[best].m_bPlace && best != target)
				continue;	// no way through an aircraft's own place
			for (int o = 0; o < count; o++)
			{
				if (done[o] || o == avoided || !Linked(best, o) || !LinkFits(best, o, span))
					continue;
				float d = vector.DistanceXZ(m_aTaxiNodes[best].m_vPosition, m_aTaxiNodes[o].m_vPosition);
				if (onRunway[best] && onRunway[o])
					d *= RUNWAY_COST;
				d += dist[best];
				if (d < dist[o])
				{
					dist[o] = d;
					next[o] = best;
				}
			}
		}

		// another aircraft's place is no point to join at
		array<bool> taken = {};
		for (int tn = 0; tn < count; tn++)
		{
			taken.Insert(m_aTaxiNodes[tn].m_bPlace && tn != target);
			if (taken[tn])
				dist[tn] = 1e12;
		}

		// where to join the network: one of the nodes close by (the nearest, or up to JOIN_SLACK metres further), never
		// a far one straight across the grass
		vector fwd = forward;
		fwd[1] = 0;
		fwd.Normalize();
		float nearest = 1e12;
		float nearestAny = 1e12;	// ... of all nodes, also those with no way to the target
		for (int n = 0; n < count; n++)
		{
			if (!taken[n])
				nearestAny = Math.Min(nearestAny, vector.DistanceXZ(m_aTaxiNodes[n].m_vPosition, from));
			if (dist[n] < 1e12)
				nearest = Math.Min(nearest, vector.DistanceXZ(m_aTaxiNodes[n].m_vPosition, from));
		}
		// with the tarmac marked, the straight leg to the joining node must stay on it (else the aircraft cuts across
		// the grass to a taxilane behind the runway edge); only if no node can be reached that way is any taken
		bool paved = HasPavedAreas();
		array<bool> pavedLeg = {};
		float nearestPaved = 1e12;
		for (int pn = 0; pn < count; pn++)
		{
			pavedLeg.Insert(paved && dist[pn] < 1e12 && IsPavedLine(from, m_aTaxiNodes[pn].m_vPosition));
			if (pavedLeg[pn])
				nearestPaved = Math.Min(nearestPaved, vector.DistanceXZ(m_aTaxiNodes[pn].m_vPosition, from));
		}
		// standing at a node: no straight join along a taxiway from it that is too narrow
		int at0 = -1;
		if (nearestAny < 15)
		{
			for (int an = 0; an < count; an++)
			{
				if (!taken[an] && vector.DistanceXZ(m_aTaxiNodes[an].m_vPosition, from) <= nearestAny)
					at0 = an;
			}
		}
		int start = -1;
		float startCost = 1e12;
		for (int pass = 0; pass < 2 && start < 0; pass++)
		{
		if (pass == 0 && nearestPaved >= 1e12)
			continue;
		// the aircraft stands on a part of the network with no way to the target (its own nodes are much nearer than
		// any that lead there): no path, rather than a leg off the tarmac across to the other network
		// ... nor, on an airfield with taxiways this aircraft is too wide for, any leg over the grass round them
		if (pass == 1 && span > 0 && m_aTaxiLimits && !m_aTaxiLimits.IsEmpty() && IsPaved(from))
			break;
		if (pass == 1 && (nearest > nearestAny + JOIN_SLACK || (at0 >= 0 && dist[at0] >= 1e12)))
			break;
		for (int s = 0; s < count; s++)
		{
			if (dist[s] >= 1e12 || (at0 >= 0 && at0 != s && Linked(at0, s) && !LinkFits(at0, s, span)) || !JoinFits(from, m_aTaxiNodes[s].m_vPosition, span))
				continue;
			vector to = m_aTaxiNodes[s].m_vPosition - from;
			to[1] = 0;
			float d = to.Length();
			if (pass == 0 && (!pavedLeg[s] || d > nearestPaved + JOIN_SLACK))
				continue;
			if (pass == 1 && d > nearest + JOIN_SLACK)
				continue;
			float cost = d + dist[s];
			// behind the nose (and not right under it): a turn on the spot first
			if (d > 15 && vector.Dot(to, fwd) < 0)
				cost += 1000;
			if (cost < startCost)
			{
				startCost = cost;
				start = s;
			}
		}
		}
		if (start < 0)
			return false;
		int at = start;
		int guard = 0;
		while (at >= 0 && guard <= count)
		{
			vector p = m_aTaxiNodes[at].m_vPosition;
			p[1] = 0;
			path.Insert(p);
			at = next[at];
			guard++;
		}
		// the first point already under the aircraft: drop it
		if (path.Count() > 1 && vector.DistanceXZ(path[0], from) < 5)
			path.RemoveOrdered(0);
		if (paved)
			SmoothPath(from, path);
		return !path.IsEmpty();
	}

	static const float JOG_MAX = 15;		//!< a path point this close to the line past it is a jog (dropped if the line is paved)
	static const float JOG_CLEARANCE = 4;	//!< ... and the line this far either side of it too (the wheels)

	//! Small jogs out of the path (where lines were joined a few metres apart): a point close to the straight line from
	//! the point before it to the one after is dropped when that line, with room for the wheels, is on the tarmac
	protected void SmoothPath(vector from, notnull array<vector> path)
	{
		int i = 0;
		while (i < path.Count() - 1)
		{
			vector a = from;
			if (i > 0)
				a = path[i - 1];
			a[1] = 0;
			vector b = path[i + 1];
			if (DistanceToSegmentXZ(path[i], a, b) < JOG_MAX && IsPavedClear(a, b, JOG_CLEARANCE))
				path.RemoveOrdered(i);
			else
				i++;
		}
	}

	//! The line a-b and the lines clearance metres either side of it are paved
	bool IsPavedClear(vector a, vector b, float clearance)
	{
		vector d = b - a;
		d[1] = 0;
		if (d.LengthSq() < 0.01)
			return IsPaved(a);
		d.Normalize();
		vector n = Vector(-d[2], 0, d[0]) * clearance;
		return IsPavedLine(a, b) && IsPavedLine(a + n, b + n) && IsPavedLine(a - n, b - n);
	}

	protected bool Linked(int a, int b)
	{
		R3D_AirfieldTaxiNode na = m_aTaxiNodes[a];
		R3D_AirfieldTaxiNode nb = m_aTaxiNodes[b];
		return (na.m_aLinks && na.m_aLinks.Contains(nb.m_sName)) || (nb.m_aLinks && nb.m_aLinks.Contains(na.m_sName));
	}

	//! An aircraft of this wing span fits the taxiway between two linked nodes (0: not asked)
	//! A straight leg does not run along a taxiway too narrow for this wing span
	protected bool JoinFits(vector a, vector b, float span)
	{
		if (span <= 0 || !m_aTaxiLimits)
			return true;
		int steps = Math.Ceil(vector.DistanceXZ(a, b) / 5);
		foreach (R3D_AirfieldTaxiLimit l : m_aTaxiLimits)
		{
			if (span <= l.m_fMaxSpan || FindNode(l.m_sA) < 0 || FindNode(l.m_sB) < 0)
				continue;
			vector la = GetNodePosition(l.m_sA);
			vector lb = GetNodePosition(l.m_sB);
			for (int i = 0; i <= steps; i++)
			{
				vector p = a;
				if (steps > 0)
					p = a + (b - a) * (i * 1.0 / steps);
				if (vector.DistanceXZ(p, la) > 25 && vector.DistanceXZ(p, lb) > 25 && DistanceToSegmentXZ(p, la, lb) < 8)
					return false;
			}
		}
		return true;
	}

	protected bool LinkFits(int a, int b, float span)
	{
		if (span <= 0 || !m_aTaxiLimits)
			return true;
		string na = m_aTaxiNodes[a].m_sName;
		string nb = m_aTaxiNodes[b].m_sName;
		foreach (R3D_AirfieldTaxiLimit l : m_aTaxiLimits)
		{
			if (span > l.m_fMaxSpan && ((l.m_sA == na && l.m_sB == nb) || (l.m_sA == nb && l.m_sB == na)))
				return false;
		}
		return true;
	}
}

//! The list of airfield files (Configs/Airfields/R3D_Airfields.conf). A map mod adds its airfields by overriding this
//! list with its own entries added, or from script with R3D_Airfields.Register.
[BaseContainerProps(configRoot: true)]
class R3D_AirfieldList
{
	[Attribute(UIWidgets.ResourceNamePicker, desc: "Airfield configs (R3D_AirfieldData)", params: "conf class=R3D_AirfieldData")]
	ref array<ResourceName> m_aAirfields;
}

//! Airfields of the world being played, loaded once
class R3D_Airfields
{
	static const ResourceName LIST = "{6F0A1D3E5B2C4A71}Configs/Airfields/R3D_Airfields.conf";
	protected static ref array<ref R3D_AirfieldData> s_aAll;
	protected static ref array<ref R3D_AirfieldData> s_aRegistered = {};
	protected static ref array<ref R3D_AirfieldData> s_aRetired = {};	// replaced by a rebuild: kept alive for whoever still holds them
	protected static ref array<string> s_aMarkerBuilt = {};
	protected static string s_sWorld;
	protected static bool s_bDirty;

	//! A map or scenario mod adds its airfields here: modded class R3D_Airfields, override, call super first, then insert
	//! the path of every R3D_AirfieldData config
	void CollectConfigs(notnull array<ResourceName> configs)
	{
		R3D_AirfieldList list = R3D_AirfieldList.Cast(LoadConfig(LIST));
		if (list && list.m_aAirfields)
			configs.InsertAll(list.m_aAirfields);
	}

	//! Airfields of the current world: the configs listed in R3D_Airfields.conf, those registered from script, and
	//! those built from airfield markers placed in the world (R3D_AirfieldMarkerEntity), which replace a config or
	//! registered airfield of the same name
	static array<ref R3D_AirfieldData> GetAll()
	{
		string world;
		if (GetGame())
			world = GetGame().GetWorldFile();
		world.ToLower();
		if (s_aAll && s_sWorld == world && !s_bDirty)
			return s_aAll;
		if (s_sWorld != world)
			s_aRegistered.Clear();
		if (s_sWorld != world)
			s_aRetired.Clear();
		else if (s_aAll)
		{
			foreach (R3D_AirfieldData old : s_aAll)
				s_aRetired.Insert(old);
		}
		s_sWorld = world;
		s_bDirty = false;
		s_aAll = {};
		s_aMarkerBuilt.Clear();
		array<ResourceName> configs = {};
		R3D_Airfields airfields = new R3D_Airfields();
		airfields.CollectConfigs(configs);
		foreach (ResourceName res : configs)
		{
			R3D_AirfieldData a = R3D_AirfieldData.Cast(LoadConfig(res));
			if (a && InWorld(a, world))
				Replace(a);	// a later one of the same name takes the place of the earlier
		}
		foreach (R3D_AirfieldData reg : s_aRegistered)
			Replace(reg);
		foreach (R3D_AirfieldData built : R3D_AirfieldBuilder.BuildAll(R3D_AirfieldMarkerEntity.GetMarkers()))
		{
			Replace(built);
			s_aMarkerBuilt.Insert(built.m_sName);
		}
		return s_aAll;
	}

	//! Add an airfield from script (a mission or map mod), for this world
	static void Register(R3D_AirfieldData airfield)
	{
		if (!airfield)
			return;
		GetAll();
		if (!s_aRegistered.Contains(airfield))
			s_aRegistered.Insert(airfield);
		// markers placed in the world win over an airfield of the same name from script
		if (!s_aMarkerBuilt.Contains(airfield.m_sName))
			Replace(airfield);
	}

	//! Airfield markers came or went: rebuild on the next query
	static void MarkersChanged()
	{
		s_bDirty = true;
	}

	protected static void Replace(R3D_AirfieldData airfield)
	{
		for (int i = s_aAll.Count() - 1; i >= 0; i--)
		{
			if (s_aAll[i].m_sName == airfield.m_sName && s_aAll[i] != airfield)
				s_aAll.Remove(i);
		}
		if (!s_aAll.Contains(airfield))
			s_aAll.Insert(airfield);
	}

	static R3D_AirfieldData Find(string name)
	{
		foreach (R3D_AirfieldData a : GetAll())
		{
			if (a.m_sName == name)
				return a;
		}
		return null;
	}

	//! Airfield with a runway threshold closest to a position
	static R3D_AirfieldData FindNearest(vector pos)
	{
		R3D_AirfieldData best;
		float bestD = 1e12;
		foreach (R3D_AirfieldData a : GetAll())
		{
			if (!a.m_aRunways)
				continue;
			foreach (R3D_AirfieldRunway r : a.m_aRunways)
			{
				float d = vector.DistanceXZ(pos, r.m_vThreshold);
				if (d < bestD)
				{
					bestD = d;
					best = a;
				}
			}
		}
		return best;
	}

	protected static bool InWorld(R3D_AirfieldData a, string worldLower)
	{
		if (!a.m_aWorlds || a.m_aWorlds.IsEmpty())
			return true;
		foreach (string w : a.m_aWorlds)
		{
			string wl = w;
			wl.ToLower();
			if (!wl.IsEmpty() && worldLower.Contains(wl))
				return true;
		}
		return false;
	}

	protected static Managed LoadConfig(ResourceName res)
	{
		if (res.IsEmpty())
			return null;
		Resource holder = BaseContainerTools.LoadContainer(res);
		if (!holder || !holder.IsValid())
		{
			Print("R3D_Airfields: cannot load " + res, LogLevel.WARNING);
			return null;
		}
		return BaseContainerTools.CreateInstanceFromContainer(holder.GetResource().ToBaseContainer());
	}
}

//! Writes an airfield (e.g. one built from markers placed in a world) as R3D_AirfieldData config text, paved ground
//! included, so a map's airfield can ship as a config for worlds that do not have the markers (R3D_Airfields.conf).
class R3D_AirfieldExport
{
	static string N(float v)
	{
		return (Math.Round(v * 100) / 100).ToString();
	}

	//! A name for inside quotes (a quote would end the string)
	static string Q(string s)
	{
		string q = s;
		q.Replace("\"", "'");
		return "\"" + q + "\"";
	}

	static string V(vector v)
	{
		return N(v[0]) + " " + N(v[1]) + " " + N(v[2]);
	}

	static string ToConfigText(notnull R3D_AirfieldData a)
	{
		string s = "R3D_AirfieldData {\n";
		s += " m_sName " + Q(a.m_sName) + "\n";
		if (a.m_aWorlds && !a.m_aWorlds.IsEmpty())
		{
			s += " m_aWorlds {\n";
			foreach (string w : a.m_aWorlds)
				s += "  " + Q(w) + "\n";
			s += " }\n";
		}
		s += " m_aRunways {\n";
		foreach (R3D_AirfieldRunway r : a.m_aRunways)
		{
			s += "  R3D_AirfieldRunway {\n";
			s += "   m_sName " + Q(r.m_sName) + "\n";
			s += "   m_vThreshold " + V(r.m_vThreshold) + "\n";
			s += "   m_fHeading " + N(r.m_fHeading) + "\n";
			s += "   m_fLength " + N(r.m_fLength) + "\n";
			s += "   m_fWidth " + N(r.m_fWidth) + "\n";
			s += "   m_bLanding " + r.m_bLanding.ToString(true) + "\n";
			s += "   m_bTakeoff " + r.m_bTakeoff.ToString(true) + "\n";
			s += "   m_fTouchdownAlong " + N(r.m_fTouchdownAlong) + "\n";
			if (!r.m_sPrimaryTurnoff.IsEmpty())
				s += "   m_sPrimaryTurnoff \"" + r.m_sPrimaryTurnoff + "\"\n";
			if (!r.m_sSecondaryTurnoff.IsEmpty())
				s += "   m_sSecondaryTurnoff \"" + r.m_sSecondaryTurnoff + "\"\n";
			s += "  }\n";
		}
		s += " }\n";
		s += " m_aTaxiNodes {\n";
		foreach (R3D_AirfieldTaxiNode t : a.m_aTaxiNodes)
		{
			s += "  R3D_AirfieldTaxiNode {\n";
			s += "   m_sName " + Q(t.m_sName) + "\n";
			s += "   m_vPosition " + V(t.m_vPosition) + "\n";
			if (t.m_aLinks && !t.m_aLinks.IsEmpty())
			{
				s += "   m_aLinks {\n";
				foreach (string l : t.m_aLinks)
					s += "    " + Q(l) + "\n";
				s += "   }\n";
			}
			s += "  }\n";
		}
		s += " }\n";
		s += " m_aSpots {\n";
		foreach (R3D_AirfieldSpot sp : a.m_aSpots)
		{
			s += "  R3D_AirfieldSpot {\n";
			s += "   m_sName " + Q(sp.m_sName) + "\n";
			s += "   m_eType " + typename.EnumToString(R3D_EAirfieldSpot, sp.m_eType) + "\n";
			s += "   m_sNode " + Q(sp.m_sNode) + "\n";
			if (!sp.m_sRunway.IsEmpty())
				s += "   m_sRunway " + Q(sp.m_sRunway) + "\n";
			if (sp.m_fHeading >= 0)
				s += "   m_fHeading " + N(sp.m_fHeading) + "\n   m_fTurnRoom " + N(sp.m_fTurnRoom) + "\n";
			s += "  }\n";
		}
		s += " }\n";
		s += " m_fPatternHeight " + N(a.m_fPatternHeight) + "\n";
		if (a.m_aPaved && !a.m_aPaved.IsEmpty())
		{
			s += " m_aPaved {\n";
			foreach (R3D_AirfieldPavedArea p : a.m_aPaved)
			{
				s += "  R3D_AirfieldPavedArea {\n   m_aOutline {\n   ";
				foreach (vector q : p.m_aOutline)
					s += " " + V(q);
				s += "\n   }\n  }\n";
			}
			s += " }\n";
		}
		if (a.m_aLanes && !a.m_aLanes.IsEmpty())
		{
			s += " m_aLanes {\n";
			foreach (R3D_AirfieldPavedLane ln : a.m_aLanes)
				s += "  R3D_AirfieldPavedLane {\n   m_vA " + V(ln.m_vA) + "\n   m_vB " + V(ln.m_vB) + "\n   m_fWidth " + N(ln.m_fWidth) + "\n  }\n";
			s += " }\n";
		}
		if (a.m_aTaxiLimits && !a.m_aTaxiLimits.IsEmpty())
		{
			s += " m_aTaxiLimits {\n";
			foreach (R3D_AirfieldTaxiLimit tl : a.m_aTaxiLimits)
				s += "  R3D_AirfieldTaxiLimit {\n   m_sA \"" + tl.m_sA + "\"\n   m_sB \"" + tl.m_sB + "\"\n   m_fMaxSpan " + N(tl.m_fMaxSpan) + "\n  }\n";
			s += " }\n";
		}
		s += "}\n";
		return s;
	}

	//! Write it to a file, e.g. "$profile:R3D/Arland.conf"; false if the file cannot be written
	static bool Write(notnull R3D_AirfieldData a, string path)
	{
		FileHandle fh = FileIO.OpenFile(path, FileMode.WRITE);
		if (!fh)
			return false;
		fh.Write(ToConfigText(a));
		fh.Close();
		return true;
	}
}