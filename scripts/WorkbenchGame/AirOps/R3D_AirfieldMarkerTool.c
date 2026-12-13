#ifdef WORKBENCH
//! World Editor tool: places airfield layout markers (a polyline shape with an R3D_AirfieldMarkerEntity child) where
//! the camera looks, lined up with the camera's heading, in the current layer. Drag the shape's points onto the
//! runway edges, apron edges and taxilane centrelines. "Check airfield" builds the airfield from the markers in the
//! world and reports what it found (and the problems), the same way the game does at start.
[WorkbenchToolAttribute(
	"R3D Airfield Markers",
	"Mark an airfield's runways, aprons, taxilanes, touchdown zones and turnoffs for R3D aircraft AI."
	+ "\n1. Set the airfield name."
	+ "\n2. Look at the spot and press a marker button: it is placed in front of the camera, along the camera heading."
	+ "\n3. Move the shape's points: runway/apron/touchdown zone outlines on the paved edges; taxilanes and turnoffs on"
	+ "\n   the centreline (a turnoff from the runway centreline to a taxilane; lines join where their points meet)."
	+ "\n4. Press Check airfield.",
	awesomeFontCode: 0xF072)]
class R3D_AirfieldMarkerTool : WorldEditorTool
{
	[Attribute("Arland", UIWidgets.EditBox, "Airfield name: every marker of one airfield carries the same name", category: "Airfield")]
	protected string m_sAirfield;

	[Attribute("20", UIWidgets.EditBox, "New taxilanes and turnoffs: paved width, metres", category: "Airfield")]
	protected float m_fLaneWidth;

	[Attribute("0", UIWidgets.ComboBox, "New aprons: what aircraft stop there for", "", ParamEnumArray.FromEnum(R3D_EAirfieldSpot), category: "Airfield")]
	protected R3D_EAirfieldSpot m_eApronSpot;

	[Attribute("1200", UIWidgets.EditBox, "New runway outline: length, metres", category: "Sizes")]
	protected float m_fRunwayLength;

	[Attribute("60", UIWidgets.EditBox, "New runway outline: width, metres", category: "Sizes")]
	protected float m_fRunwayWidth;

	[Attribute("150 80", UIWidgets.EditBox, "New apron outline: length and width, metres", category: "Sizes")]
	protected vector m_vApronSize;

	[Attribute("300", UIWidgets.EditBox, "New touchdown zone: length, metres (as wide as the runway)", category: "Sizes")]
	protected float m_fTouchdownLength;

	//------------------------------------------------------------------------------------------------
	[ButtonAttribute("Runway bounds")]
	protected void AddRunway()
	{
		Place(R3D_EAirfieldMarker.RUNWAY, "Runway", Rect(m_fRunwayLength, m_fRunwayWidth), true, "1 1 1 1");
	}

	[ButtonAttribute("Apron bounds")]
	protected void AddApron()
	{
		Place(R3D_EAirfieldMarker.APRON, "Apron", Rect(m_vApronSize[0], m_vApronSize[1]), true, "0.2 0.6 1 1");
	}

	[ButtonAttribute("Taxilane")]
	protected void AddTaxilane()
	{
		Place(R3D_EAirfieldMarker.TAXILANE, "Taxilane", {"0 0 -50", "0 0 0", "0 0 50"}, false, "1 0.85 0 1");
	}

	[ButtonAttribute("Touchdown zone")]
	protected void AddTouchdownZone()
	{
		Place(R3D_EAirfieldMarker.TOUCHDOWN_ZONE, "Touchdown zone", Rect(m_fTouchdownLength, m_fRunwayWidth * 0.8), true, "0.2 1 0.2 1");
	}

	[ButtonAttribute("Turnoff")]
	protected void AddTurnoff()
	{
		Place(R3D_EAirfieldMarker.TURNOFF, "Turnoff", {"0 0 0", "30 0 30", "40 0 80"}, false, "1 0.4 0 1");
	}

	[ButtonAttribute("Check airfield")]
	protected void CheckAirfield()
	{
		array<R3D_AirfieldMarkerEntity> markers = {};
		foreach (R3D_AirfieldMarkerEntity m : R3D_AirfieldMarkerEntity.GetMarkers())
		{
			if (m && m.m_sAirfield == m_sAirfield)
				markers.Insert(m);
		}
		if (markers.IsEmpty())
		{
			Print("R3D Airfield Markers: no markers named '" + m_sAirfield + "' in this world", LogLevel.WARNING);
			return;
		}
		R3D_AirfieldBuilder builder = new R3D_AirfieldBuilder();
		R3D_AirfieldData a = builder.Build(m_sAirfield, markers);
		foreach (R3D_AirfieldRunway r : a.m_aRunways)
			PrintFormat("R3D Airfield Markers: runway %1: threshold %2, heading %3, %4 x %5 m, touchdown aim %6 m", r.m_sName, r.m_vThreshold, r.m_fHeading.ToString(-1, 1), r.m_fLength.ToString(-1, 0), r.m_fWidth.ToString(-1, 0), r.m_fTouchdownAlong.ToString(-1, 0));
		foreach (R3D_AirfieldSpot s : a.m_aSpots)
			PrintFormat("R3D Airfield Markers: spot '%1' (%2) at %3", s.m_sName, typename.EnumToString(R3D_EAirfieldSpot, s.m_eType), a.GetNodePosition(s.m_sNode));
		// the taxi network in one piece (FindTaxiPath would join a separate piece straight across the grass)
		int problems;
		int nodeCount = a.m_aTaxiNodes.Count();
		array<int> piece = {};
		for (int ni = 0; ni < nodeCount; ni++)
			piece.Insert(-1);
		int pieces;
		for (int sn = 0; sn < nodeCount; sn++)
		{
			if (piece[sn] >= 0)
				continue;
			array<int> stack = {sn};
			piece[sn] = pieces;
			while (!stack.IsEmpty())
			{
				int at = stack[stack.Count() - 1];
				stack.Remove(stack.Count() - 1);
				for (int o = 0; o < nodeCount; o++)
				{
					if (piece[o] >= 0)
						continue;
					R3D_AirfieldTaxiNode na = a.m_aTaxiNodes[at];
					R3D_AirfieldTaxiNode nb = a.m_aTaxiNodes[o];
					if ((na.m_aLinks && na.m_aLinks.Contains(nb.m_sName)) || (nb.m_aLinks && nb.m_aLinks.Contains(na.m_sName)))
					{
						piece[o] = pieces;
						stack.Insert(o);
					}
				}
			}
			pieces++;
		}
		if (pieces > 1)
		{
			problems++;
			for (int pc = 0; pc < pieces; pc++)
			{
				int first = piece.Find(pc);
				PrintFormat("R3D Airfield Markers: taxi network piece %1 of %2 starts at %3 (lines that do not meet: move an end onto the other line)", pc + 1, pieces, a.m_aTaxiNodes[first].m_vPosition, level: LogLevel.WARNING);
			}
		}

		// every spot reachable from every other one
		foreach (R3D_AirfieldSpot from : a.m_aSpots)
		{
			foreach (R3D_AirfieldSpot to : a.m_aSpots)
			{
				if (from == to)
					continue;
				array<vector> path = {};
				vector p = a.GetNodePosition(from.m_sNode);
				if (!a.FindTaxiPath(p, "0 0 1", to.m_sNode, path))
				{
					problems++;
					PrintFormat("R3D Airfield Markers: NO taxi path from '%1' to '%2' (lines not joined?)", from.m_sName, to.m_sName, level: LogLevel.WARNING);
				}
			}
		}
		// taxi nodes off the paved area
		foreach (R3D_AirfieldTaxiNode n : a.m_aTaxiNodes)
		{
			if (!a.IsPaved(n.m_vPosition, 0.5))
			{
				problems++;
				PrintFormat("R3D Airfield Markers: taxi node %1 at %2 is outside every outline and lane", n.m_sName, n.m_vPosition, level: LogLevel.WARNING);
			}
		}
		PrintFormat("R3D Airfield Markers: '%1' checked: %2 markers, %3 runway directions, %4 taxi nodes, %5 spots, %6 problems", m_sAirfield, markers.Count(), a.m_aRunways.Count(), a.m_aTaxiNodes.Count(), a.m_aSpots.Count(), problems);
	}

	//------------------------------------------------------------------------------------------------
	//! A rectangle centred on the origin, long along z
	protected static array<vector> Rect(float length, float width)
	{
		float l = length * 0.5;
		float w = width * 0.5;
		return {Vector(-w, 0, -l), Vector(w, 0, -l), Vector(w, 0, l), Vector(-w, 0, l)};
	}

	//! A polyline (points in the camera heading's frame, x right, z ahead) in front of the camera with a marker child
	protected void Place(R3D_EAirfieldMarker type, string label, array<vector> localPoints, bool closed, string colour)
	{
		BaseWorld world = m_API.GetWorld();
		if (!world)
			return;
		vector cam[4];
		world.GetCurrentCamera(cam);
		vector fwd = cam[2];
		fwd[1] = 0;
		if (fwd.LengthSq() < 0.0001)
			fwd = "0 0 1";
		fwd.Normalize();
		vector right = Vector(fwd[2], 0, -fwd[0]);
		// where the camera looks at the ground, at most 2 km away; straight below it if it looks up
		vector at = cam[3] + fwd * 100;
		TraceParam tr = new TraceParam();
		tr.Start = cam[3];
		tr.End = cam[3] + cam[2] * 2000;
		tr.Flags = TraceFlags.WORLD;
		float hit = world.TraceMove(tr, null);
		if (hit < 1 && cam[2][1] < -0.05)
			at = tr.Start + (tr.End - tr.Start) * hit;
		at[1] = m_API.GetTerrainSurfaceY(at[0], at[2]);

		string name = string.Format("R3D_%1_%2", m_sAirfield, label);
		name.Replace(" ", "");
		int layer = m_API.GetCurrentEntityLayerId();
		m_API.BeginEntityAction("R3D airfield marker: " + label);
		IEntitySource shapeSrc = m_API.CreateEntity("PolylineShapeEntity", name, layer, null, at, vector.Zero);
		if (!shapeSrc)
		{
			m_API.EndEntityAction();
			Print("R3D Airfield Markers: could not create the shape", LogLevel.ERROR);
			return;
		}
		m_API.SetVariableValue(shapeSrc, null, "IsClosed", closed.ToString());
		m_API.SetVariableValue(shapeSrc, null, "LineColor", colour);
		foreach (int i, vector lp : localPoints)
		{
			vector w = at + right * lp[0] + fwd * lp[2];
			w[1] = m_API.GetTerrainSurfaceY(w[0], w[2]) + 0.2;
			vector rel = w - at;
			m_API.CreateObjectArrayVariableMember(shapeSrc, null, "Points", "ShapePoint", i);
			m_API.SetVariableValue(shapeSrc, {new ContainerIdPathEntry("Points", i)}, "Position", string.Format("%1 %2 %3", rel[0], rel[1], rel[2]));
		}
		IEntitySource markerSrc = m_API.CreateEntity("R3D_AirfieldMarkerEntity", "", layer, shapeSrc, vector.Zero, vector.Zero);
		if (markerSrc)
		{
			m_API.SetVariableValue(markerSrc, null, "m_eType", ((int)type).ToString());
			m_API.SetVariableValue(markerSrc, null, "m_sAirfield", m_sAirfield);
			m_API.SetVariableValue(markerSrc, null, "m_sName", label);
			if (type == R3D_EAirfieldMarker.TAXILANE || type == R3D_EAirfieldMarker.TURNOFF)
				m_API.SetVariableValue(markerSrc, null, "m_fWidth", m_fLaneWidth.ToString());
			if (type == R3D_EAirfieldMarker.APRON)
				m_API.SetVariableValue(markerSrc, null, "m_eSpot", ((int)m_eApronSpot).ToString());
		}
		m_API.EndEntityAction();
		m_API.ClearEntitySelection();
		m_API.AddToEntitySelection(shapeSrc);
		PrintFormat("R3D Airfield Markers: %1 placed at %2 (heading %3) in layer %4: drag its points into place", label, at, (Math.Atan2(fwd[0], fwd[2]) * Math.RAD2DEG).ToString(-1, 0), layer);
	}
}
#endif
