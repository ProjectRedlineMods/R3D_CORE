//! Arma Reforger. Show the Game Master's flight boundaries on the terrain and on the editor map.
//! Read position and size on each menu update so moves, edits and late joins share one display.
modded class SCR_MapEditorUIComponent
{
	protected CanvasWidget m_R3D_FlightCanvas;
	protected ref array<ref CanvasWidgetCommand> m_aR3D_FlightLines = {};

	override protected void OnMenuUpdate()
	{
		super.OnMenuUpdate();
		array<R3D_EditableFlightPointComponent> stations = R3D_EditableFlightPointComponent.GetStations();
		if (stations.IsEmpty() || !m_EditorManager || !m_EditorManager.IsOpened() || m_EditorManager.IsLimited() || m_EditorManager.GetCurrentMode() != EEditorMode.EDIT)
		{
			R3D_ClearFlightMap();
			return;
		}

		bool onMap = IsEditorMapOpen();
		m_aR3D_FlightLines.Clear();
		foreach (R3D_EditableFlightPointComponent point : stations)
		{
			if (!point || !point.GetOwner() || !point.HasEntityState(EEditableEntityState.VISIBLE))
				continue;
			bool square = point.GetTask() == R3D_EFlightTask.PATROL;
			float extent = point.GetRadius();
			int color = 0xFF45DBF4;
			if (square)
			{
				extent = point.GetAreaSize() * 0.5;
				color = 0xFFFFBA43;
			}
			if (extent <= 0)
				continue;
			vector centre = point.GetOwner().GetOrigin();
			if (onMap)
				R3D_DrawFlightMap(centre, extent, square, color);
			else
				R3D_DrawFlightArea(centre, extent, square, color);
		}
		if (m_R3D_FlightCanvas)
			m_R3D_FlightCanvas.SetDrawCommands(m_aR3D_FlightLines);
	}

	//! Draw once per frame like the editor's waypoint lines. No world entities or persistent shapes.
	protected void R3D_DrawFlightArea(vector centre, float extent, bool square, int color)
	{
		ShapeFlags flags = ShapeFlags.VISIBLE | ShapeFlags.ONCE | ShapeFlags.NOZBUFFER;
		if (!square)
		{
			Shape.CreateCircle(color, flags, centre, extent, 96, 2);
			return;
		}
		vector corners[4];
		corners[0] = centre + Vector(-extent, 0, -extent);
		corners[1] = centre + Vector(extent, 0, -extent);
		corners[2] = centre + Vector(extent, 0, extent);
		corners[3] = centre + Vector(-extent, 0, extent);
		Shape.CreateLinesLoop(color, flags, corners, 4, 2);
	}

	//! Own canvas so the map's selection and drawing tools keep their commands and mouse input.
	protected void R3D_DrawFlightMap(vector centre, float extent, bool square, int color)
	{
		if (!m_R3D_FlightCanvas)
		{
			if (!m_MapEntity.GetMapWidget() || !m_MapEntity.GetMapWidget().GetParent())
				return;
			Widget frame = m_MapEntity.GetMapWidget().GetParent();
			WidgetFlags flags = WidgetFlags.VISIBLE | WidgetFlags.IGNORE_CURSOR | WidgetFlags.BLEND;
			m_R3D_FlightCanvas = CanvasWidget.Cast(GetGame().GetWorkspace().CreateWidget(WidgetType.CanvasWidgetTypeID, flags, Color.White, 0, frame));
			if (!m_R3D_FlightCanvas)
				return;
			FrameSlot.SetAnchorMin(m_R3D_FlightCanvas, 0, 0);
			FrameSlot.SetAnchorMax(m_R3D_FlightCanvas, 1, 1);
			FrameSlot.SetOffsets(m_R3D_FlightCanvas, 0, 0, 0, 0);
		}
		int x, y;
		m_MapEntity.WorldToScreen(centre[0], centre[2], x, y, true);
		R3D_MapOutline(x, y, extent * m_MapEntity.GetCurrentZoom(), square, color);
		// Keep the centre visible even if the entire perimeter is off screen.
		R3D_MapOutline(x, y, 5, square, color);
	}

	//! A dark line with a narrower coloured one on top. The command's own outline covers the line colour.
	protected void R3D_MapOutline(float x, float y, float r, bool square, int color)
	{
		R3D_MapLine(x, y, r, square, 0xFF17202C, 6);
		R3D_MapLine(x, y, r, square, color, 3);
	}

	protected void R3D_MapLine(float x, float y, float r, bool square, int color, float width)
	{
		LineDrawCommand line = new LineDrawCommand();
		line.m_iColor = color;
		line.m_fWidth = width;
		line.m_fOutlineWidth = 0;
		line.m_bShouldEnclose = true;
		if (square)
			line.m_Vertices = {x - r, y - r, x + r, y - r, x + r, y + r, x - r, y + r};
		else
		{
			line.m_Vertices = {};
			m_R3D_FlightCanvas.TessellateCircle(Vector(x, y, 0), r, 96, line.m_Vertices);
		}
		m_aR3D_FlightLines.Insert(line);
	}

	protected void R3D_ClearFlightMap()
	{
		if (m_R3D_FlightCanvas)
			m_R3D_FlightCanvas.RemoveFromHierarchy();
		m_R3D_FlightCanvas = null;
		m_aR3D_FlightLines.Clear();
	}

	override protected void OnMapClose(MapConfiguration config)
	{
		R3D_ClearFlightMap();
		super.OnMapClose(config);
	}

	override void HandlerDeattached(Widget w)
	{
		R3D_ClearFlightMap();
		super.HandlerDeattached(w);
	}
}
