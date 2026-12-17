//! Builds R3D_AirfieldData from the airfield markers placed in the world (R3D_AirfieldMarkerEntity):
//! - RUNWAY outline: the runway both ways (thresholds at the ends of its long axis, named by heading: 07 / 25), its
//!   centreline as taxi nodes (each end, and where turnoffs join), a line-up spot near each end;
//! - TOUCHDOWN_ZONE: the touchdown aim point of the runway end it lies toward;
//! - TAXILANE and TURNOFF lines: taxi nodes on their points, linked along them; lines meet where their points are
//!   close, or where one ends on another; a turnoff's end on the runway joins the runway centreline;
//! - APRON outline: a spot (parking or supply dump) on the taxi node inside it nearest its middle.
//! Runways, aprons and the lanes' widths make the airfield's paved area (R3D_AirfieldData.IsPaved).
class R3D_AirfieldBuilder
{
	static const float MERGE_RADIUS = 6;		//!< line points this close are one taxi node
	static const float JOIN_RADIUS = 15;		//!< a line ending this close to another line joins it there
	static const float LINEUP_INSET = 60;		//!< line-up node: this far in from each runway end

	protected ref R3D_AirfieldData m_Af;
	protected ref array<vector> m_aPos = {};
	protected ref array<ref array<int>> m_aLinks = {};

	//------------------------------------------------------------------------------------------------
	//! One airfield per marker airfield name
	static array<ref R3D_AirfieldData> BuildAll(array<R3D_AirfieldMarkerEntity> markers)
	{
		array<ref R3D_AirfieldData> result = {};
		if (!markers || markers.IsEmpty())
			return result;
		array<string> names = {};
		foreach (R3D_AirfieldMarkerEntity m : markers)
		{
			if (m && !m.m_sAirfield.IsEmpty() && !names.Contains(m.m_sAirfield))
				names.Insert(m.m_sAirfield);
		}
		foreach (string name : names)
		{
			array<R3D_AirfieldMarkerEntity> mine = {};
			foreach (R3D_AirfieldMarkerEntity m2 : markers)
			{
				if (m2 && m2.m_sAirfield == name)
					mine.Insert(m2);
			}
			R3D_AirfieldBuilder b = new R3D_AirfieldBuilder();
			R3D_AirfieldData a = b.Build(name, mine);
			if (a)
				result.Insert(a);
		}
		return result;
	}

	//------------------------------------------------------------------------------------------------
	R3D_AirfieldData Build(string name, notnull array<R3D_AirfieldMarkerEntity> markers)
	{
		m_Af = new R3D_AirfieldData();
		m_Af.m_fPatternHeight = 300;	// the attribute's default (a config gets it from the attribute)
		m_Af.m_sName = name;
		m_Af.m_aRunways = {};
		m_Af.m_aTaxiNodes = {};
		m_Af.m_aSpots = {};
		// a builder used for a second airfield starts with no nodes or links of the first
		m_aPos.Clear();
		m_aLinks.Clear();
		array<vector> pts = {};

		// runways: both directions from each outline
		array<int> runwayPairs = {};	// index of the first direction of each runway in m_aRunways
		foreach (R3D_AirfieldMarkerEntity m : markers)
		{
			if (m.m_eType != R3D_EAirfieldMarker.RUNWAY)
				continue;
			if (!m.GetWorldPoints(pts) || pts.Count() < 3)
			{
				Print("R3D_AirfieldBuilder: runway outline needs 3 or more points: " + m.GetLabel(), LogLevel.WARNING);
				continue;
			}
			runwayPairs.Insert(m_Af.m_aRunways.Count());
			AddRunway(pts, m.m_sName);
			m_Af.AddPavedArea(pts);
		}

		// touchdown zones
		foreach (R3D_AirfieldMarkerEntity tdz : markers)
		{
			if (tdz.m_eType != R3D_EAirfieldMarker.TOUCHDOWN_ZONE || !tdz.GetWorldPoints(pts))
				continue;
			vector c = Centroid(pts);
			R3D_AirfieldRunway best;
			float bestD = 1e12;
			foreach (R3D_AirfieldRunway r : m_Af.m_aRunways)
			{
				if (!r.Contains(c))
					continue;
				float d = vector.DistanceXZ(c, r.m_vThreshold);
				if (d < bestD)
				{
					bestD = d;
					best = r;
				}
			}
			if (!best)
			{
				Print("R3D_AirfieldBuilder: touchdown zone not on a runway: " + tdz.GetLabel(), LogLevel.WARNING);
				continue;
			}
			float along, right;
			best.ToRunway(c, along, right);
			best.m_fTouchdownAlong = along;
		}

		// taxilanes and turnoffs: nodes along each line
		array<int> lineStart = {};
		array<int> lineEnd = {};
		array<bool> lineTurnoff = {};
		foreach (R3D_AirfieldMarkerEntity lane : markers)
		{
			bool turnoff = lane.m_eType == R3D_EAirfieldMarker.TURNOFF;
			if (lane.m_eType != R3D_EAirfieldMarker.TAXILANE && !turnoff)
				continue;
			if (!lane.GetWorldPoints(pts))
			{
				Print("R3D_AirfieldBuilder: a line needs 2 or more points: " + lane.GetLabel(), LogLevel.WARNING);
				continue;
			}
			int prev = -1;
			int first = -1;
			foreach (int i, vector p : pts)
			{
				int n = AddNode(p);
				if (first < 0)
					first = n;
				if (prev >= 0)
				{
					Link(prev, n);
					m_Af.AddPavedLane(pts[i - 1], p, lane.m_fWidth);
				}
				prev = n;
			}
			lineStart.Insert(first);
			lineEnd.Insert(prev);
			lineTurnoff.Insert(turnoff);
		}

		// runway centrelines: nodes near each end and where turnoffs (or any line end) reach the runway
		foreach (int ri : runwayPairs)
			AddRunwayNodes(m_Af.m_aRunways[ri], m_Af.m_aRunways[ri + 1], lineStart, lineEnd);

		// a line ending on another line (not at one of its points) joins it there
		foreach (int li, int s : lineStart)
		{
			JoinEnd(s);
			JoinEnd(lineEnd[li]);
		}

		// aprons: a spot each
		int apronCount;
		foreach (R3D_AirfieldMarkerEntity apron : markers)
		{
			if (apron.m_eType != R3D_EAirfieldMarker.APRON || !apron.GetWorldPoints(pts))
				continue;
			m_Af.AddPavedArea(pts);
			apronCount++;
			vector mid = Centroid(pts);
			int node = -1;
			float nodeD = 1e12;
			foreach (int ni, vector np : m_aPos)
			{
				if (!R3D_AirfieldData.InsideXZ(np, pts))
					continue;
				float nd = vector.DistanceXZ(np, mid);
				if (nd < nodeD)
				{
					nodeD = nd;
					node = ni;
				}
			}
			if (node < 0)
			{
				// no taxilane inside it: a node in its middle, joined to the nearest node
				node = NearestNode(mid);
				int added = AddNode(mid);
				if (node >= 0 && node != added)
					Link(node, added);
				node = added;
				Print("R3D_AirfieldBuilder: no taxilane inside the apron, joined its middle to the nearest taxi node: " + apron.GetLabel(), LogLevel.WARNING);
			}
			R3D_AirfieldSpot spot = new R3D_AirfieldSpot();
			spot.m_sName = apron.m_sName;
			if (spot.m_sName.IsEmpty())
				spot.m_sName = "Apron " + apronCount;
			spot.m_eType = apron.m_eSpot;
			spot.m_sNode = NodeName(node);
			m_Af.m_aSpots.Insert(spot);
		}

		// the nodes into the airfield
		foreach (int k, vector q : m_aPos)
		{
			R3D_AirfieldTaxiNode tn = new R3D_AirfieldTaxiNode();
			tn.m_sName = NodeName(k);
			tn.m_vPosition = q;
			tn.m_aLinks = {};
			foreach (int o : m_aLinks[k])
				tn.m_aLinks.Insert(NodeName(o));
			m_Af.m_aTaxiNodes.Insert(tn);
		}
		PrintFormat("R3D_AirfieldBuilder: %1 from %2 markers: %3 runway directions, %4 taxi nodes, %5 spots", name, markers.Count(), m_Af.m_aRunways.Count(), m_Af.m_aTaxiNodes.Count(), m_Af.m_aSpots.Count());
		return m_Af;
	}

	//------------------------------------------------------------------------------------------------
	//! The runway both ways from an outline: the long axis along its longest side
	protected void AddRunway(array<vector> pts, string markerName)
	{
		int n = pts.Count();
		vector dir;
		float longest = 0;
		for (int i = 0; i < n; i++)
		{
			vector e = pts[(i + 1) % n] - pts[i];
			e[1] = 0;
			float len = e.Length();
			if (len > longest)
			{
				longest = len;
				dir = e / len;
			}
		}
		vector right = Vector(dir[2], 0, -dir[0]);
		vector c = Centroid(pts);
		float smin = 1e12, smax = -1e12, xmin = 1e12, xmax = -1e12;
		foreach (vector p : pts)
		{
			vector rel = p - c;
			rel[1] = 0;
			float s = vector.Dot(rel, dir);
			float x = vector.Dot(rel, right);
			smin = Math.Min(smin, s);
			smax = Math.Max(smax, s);
			xmin = Math.Min(xmin, x);
			xmax = Math.Max(xmax, x);
		}
		vector base = c + right * ((xmin + xmax) * 0.5);
		float heading = Math.Atan2(dir[0], dir[2]) * Math.RAD2DEG;
		if (heading < 0)
			heading += 360;
		float back = heading + 180;
		if (back >= 360)
			back -= 360;
		float len2 = smax - smin;
		float width = xmax - xmin;
		R3D_AirfieldRunway ra = MakeRunway(base + dir * smin, heading, len2, width);
		R3D_AirfieldRunway rb = MakeRunway(base + dir * smax, back, len2, width);
		// the marker's name may give the runway's own designators ("Runway 07/25"): each goes to the end it is
		// closest to in heading (the charted numbers follow magnetic north and need not match the true heading)
		string nameA, nameB;
		if (Designators(markerName, nameA, nameB))
		{
			if (HeadingDiff(nameA.ToInt() * 10, heading) <= HeadingDiff(nameB.ToInt() * 10, heading))
			{
				ra.m_sName = nameA;
				rb.m_sName = nameB;
			}
			else
			{
				ra.m_sName = nameB;
				rb.m_sName = nameA;
			}
		}
		m_Af.m_aRunways.Insert(ra);
		m_Af.m_aRunways.Insert(rb);
	}

	//! "07/25" (anywhere in the text): the two designators
	protected static bool Designators(string text, out string a, out string b)
	{
		int slash = text.IndexOf("/");
		if (slash < 2 || slash + 3 > text.Length())
			return false;
		a = text.Substring(slash - 2, 2);
		b = text.Substring(slash + 1, 2);
		return a.ToInt() > 0 && b.ToInt() > 0 && a.ToInt() <= 36 && b.ToInt() <= 36;
	}

	protected static float HeadingDiff(float a, float b)
	{
		float d = Math.AbsFloat(a - b);
		while (d > 360)
			d -= 360;
		if (d > 180)
			d = 360 - d;
		return d;
	}

	protected static R3D_AirfieldRunway MakeRunway(vector threshold, float heading, float length, float width)
	{
		R3D_AirfieldRunway r = new R3D_AirfieldRunway();
		int num = Math.Round(heading / 10);
		if (num <= 0)
			num += 36;
		if (num > 36)
			num -= 36;
		r.m_sName = num.ToString(2);
		threshold[1] = 0;
		r.m_vThreshold = threshold;
		r.m_fHeading = heading;
		r.m_fLength = length;
		r.m_fWidth = width;
		r.m_bLanding = true;
		r.m_bTakeoff = true;
		return r;
	}

	//! Centreline nodes of one runway (a and b: its two directions): near each end (line-up spots) and where a line
	//! ends on it, linked along the centreline
	protected void AddRunwayNodes(R3D_AirfieldRunway a, R3D_AirfieldRunway b, array<int> lineStart, array<int> lineEnd)
	{
		float len = a.m_fLength;
		float inset = Math.Min(LINEUP_INSET, len * 0.25);
		array<float> along = {inset, len - inset};
		array<int> joinNode = {-1, -1};
		array<int> ends = {};
		ends.InsertAll(lineStart);
		ends.InsertAll(lineEnd);
		foreach (int en : ends)
		{
			vector p = m_aPos[en];
			if (!a.Contains(p))
				continue;
			float s, x;
			a.ToRunway(p, s, x);
			along.Insert(Math.Clamp(s, 0, len));
			joinNode.Insert(en);
		}
		// sort by distance along the runway
		int count = along.Count();
		for (int i = 0; i < count; i++)
		{
			for (int j = i + 1; j < count; j++)
			{
				if (along[j] < along[i])
				{
					along.SwapItems(i, j);
					joinNode.SwapItems(i, j);
				}
			}
		}
		int prev = -1;
		int lineupA = -1;
		int lineupB = -1;
		for (int k = 0; k < count; k++)
		{
			int n = AddNode(a.GetPoint(along[k]));
			if (joinNode[k] >= 0 && joinNode[k] != n)
				Link(joinNode[k], n);
			if (prev >= 0 && prev != n)
				Link(prev, n);
			prev = n;
			if (lineupA < 0 && Math.AbsFloat(along[k] - inset) < 1 && joinNode[k] < 0)
				lineupA = n;
			if (Math.AbsFloat(along[k] - (len - inset)) < 1 && joinNode[k] < 0)
				lineupB = n;
		}
		AddLineup(a, lineupA);
		AddLineup(b, lineupB);
	}

	protected void AddLineup(R3D_AirfieldRunway r, int node)
	{
		if (node < 0)
			return;
		R3D_AirfieldSpot spot = new R3D_AirfieldSpot();
		spot.m_sName = "Runway " + r.m_sName + " line-up";
		spot.m_eType = R3D_EAirfieldSpot.RUNWAY_HOLD;
		spot.m_sNode = NodeName(node);
		spot.m_sRunway = r.m_sName;
		m_Af.m_aSpots.Insert(spot);
	}

	//! A line end: joined to the closest point of another line within reach (not one it is already on)
	protected void JoinEnd(int node)
	{
		// also when two line ends met here (already two links): together they may still end on a third line
		vector p = m_aPos[node];
		int bestA = -1;
		int bestB = -1;
		float bestD = JOIN_RADIUS;
		int count = m_aPos.Count();
		for (int a = 0; a < count; a++)
		{
			foreach (int b : m_aLinks[a])
			{
				if (b < a || a == node || b == node || Linked(a, node) || Linked(b, node))
					continue;
				float d = R3D_AirfieldData.DistanceToSegmentXZ(p, m_aPos[a], m_aPos[b]);
				if (d < bestD)
				{
					bestD = d;
					bestA = a;
					bestB = b;
				}
			}
		}
		if (bestA < 0)
			return;
		// split that segment at the point closest to the line end
		vector pa = m_aPos[bestA];
		vector ab = m_aPos[bestB] - pa;
		ab[1] = 0;
		vector ap = p - pa;
		float t = Math.Clamp((ap[0] * ab[0] + ap[2] * ab[2]) / Math.Max(ab[0] * ab[0] + ab[2] * ab[2], 0.0001), 0, 1);
		int j = AddNode(pa + ab * t);
		if (j != bestA && j != bestB)
		{
			Unlink(bestA, bestB);
			Link(bestA, j);
			Link(j, bestB);
		}
		if (j != node)
			Link(node, j);
	}

	//------------------------------------------------------------------------------------------------
	protected int AddNode(vector p)
	{
		p[1] = 0;
		foreach (int i, vector q : m_aPos)
		{
			if (vector.DistanceXZ(p, q) < MERGE_RADIUS)
				return i;
		}
		m_aPos.Insert(p);
		m_aLinks.Insert(new array<int>());
		return m_aPos.Count() - 1;
	}

	protected int NearestNode(vector p)
	{
		int best = -1;
		float bestD = 1e12;
		foreach (int i, vector q : m_aPos)
		{
			float d = vector.DistanceXZ(p, q);
			if (d < bestD)
			{
				bestD = d;
				best = i;
			}
		}
		return best;
	}

	protected void Link(int a, int b)
	{
		if (a == b)
			return;
		if (!m_aLinks[a].Contains(b))
			m_aLinks[a].Insert(b);
		if (!m_aLinks[b].Contains(a))
			m_aLinks[b].Insert(a);
	}

	protected void Unlink(int a, int b)
	{
		m_aLinks[a].RemoveItem(b);
		m_aLinks[b].RemoveItem(a);
	}

	protected bool Linked(int a, int b)
	{
		return m_aLinks[a].Contains(b);
	}

	protected string NodeName(int i)
	{
		return "N" + i;
	}

	static vector Centroid(array<vector> pts)
	{
		vector c;
		foreach (vector p : pts)
			c += p;
		if (!pts.IsEmpty())
			c = c / pts.Count();
		return c;
	}
}
