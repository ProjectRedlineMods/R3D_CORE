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

	//! A taxi joins the network at the nearest node or one at most this much further away (one ahead of the nose)
	static const float JOIN_SLACK = 160;

	// paved ground (built from markers, or saved in the config by ToConfigText): outlines (runways, aprons) and lanes
	// (taxilanes, turnoffs). Taxi routes keep to it.
	[Attribute(desc: "Paved outlines (runways, aprons), world XZ")]
	ref array<ref R3D_AirfieldPavedArea> m_aPaved;

	[Attribute(desc: "Paved lanes (taxilanes, turnoffs): centreline segments with their width")]
	ref array<ref R3D_AirfieldPavedLane> m_aLanes;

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
	bool FindTurnoffPath(notnull R3D_AirfieldRunway runway, string turnoff, vector pos, float minAhead, string targetNode, notnull array<vector> path, out bool tooClose)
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
		if (!FindTaxiPath(exitPos, dir, targetNode, path))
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
	bool FindTaxiPathFacing(vector from, vector forward, string targetNode, notnull array<vector> path)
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
			if (length < 10 || vector.Dot(leg.Normalized(), fwd) < 0.7 || !IsPavedLine(here, join))
				continue;
			array<vector> way = {};
			if (n.m_sName != targetNode && !FindTaxiPath(join, leg, targetNode, way))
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
	bool FindTaxiPathAhead(vector from, vector forward, string targetNode, notnull array<vector> path)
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
			if (d < atDist)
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
			if (o == at || !Linked(at, o))
				continue;
			vector leg = next.m_vPosition - here;
			leg[1] = 0;
			if (leg.Length() < 1 || vector.Dot(leg.Normalized(), fwd) < 0.3)
				continue;
			array<vector> way = {};
			if (next.m_sName != targetNode && !FindTaxiPath(next.m_vPosition, leg, targetNode, way))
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
	bool FindTaxiPath(vector from, vector forward, string targetNode, notnull array<vector> path)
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
			for (int o = 0; o < count; o++)
			{
				if (done[o] || !Linked(best, o))
					continue;
				float d = dist[best] + vector.DistanceXZ(m_aTaxiNodes[best].m_vPosition, m_aTaxiNodes[o].m_vPosition);
				if (d < dist[o])
				{
					dist[o] = d;
					next[o] = best;
				}
			}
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
		int start = -1;
		float startCost = 1e12;
		for (int pass = 0; pass < 2 && start < 0; pass++)
		{
		if (pass == 0 && nearestPaved >= 1e12)
			continue;
		// the aircraft stands on a part of the network with no way to the target (its own nodes are much nearer than
		// any that lead there): no path, rather than a leg off the tarmac across to the other network
		if (pass == 1 && nearest > nearestAny + JOIN_SLACK)
			break;
		for (int s = 0; s < count; s++)
		{
			if (dist[s] >= 1e12)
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
		R3D_AirfieldList list = R3D_AirfieldList.Cast(LoadConfig(LIST));
		if (list && list.m_aAirfields)
		{
			foreach (ResourceName res : list.m_aAirfields)
			{
				R3D_AirfieldData a = R3D_AirfieldData.Cast(LoadConfig(res));
				if (a && InWorld(a, world))
					s_aAll.Insert(a);
			}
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