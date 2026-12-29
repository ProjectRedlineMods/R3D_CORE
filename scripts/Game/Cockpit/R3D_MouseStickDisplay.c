//! Where the mouse holds the stick (only with the game's setting "mouse control in aircraft"): a small cross with a square
//! on it in the middle of the lower part of the screen. Fades with the stick in the centre.
class R3D_MouseStickDisplay
{
	protected static const ResourceName LAYOUT = "{6A7D30A1C1E5E100}UI/layouts/Stick/R3D_MouseStick.layout";

	protected Widget m_wRoot;
	protected bool m_bFailed;
	protected float m_fSize;
	protected CanvasWidget m_wCanvas;
	protected ref array<ref CanvasWidgetCommand> m_aCommands = {};
	protected ref array<ref LineDrawCommand> m_aMarks = {};

	void ~R3D_MouseStickDisplay()
	{
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
	}

	//! stick: x roll, y pitch, -1..1; pullSign: the pitch input that raises the nose (the mark goes down for a pull)
	void Show(vector stick, int pullSign)
	{
		if (!m_wCanvas && (m_bFailed || !Create()))
			return;
		// the canvas is in screen pixels: it follows the resolution, the lines are drawn again when that changes
		float w, h;
		m_wCanvas.GetScreenSize(w, h);
		if (w < 1)
		{
			m_wCanvas.SetDrawCommands(m_aCommands);
			return;
		}
		if (w != m_fSize)
			DrawCross(w);
		float half = w * 0.5;
		float edge = w * 0.045;
		float x = half + stick[0] * (half - edge);
		float y = half + stick[1] * pullSign * (half - edge);
		foreach (LineDrawCommand mark : m_aMarks)
			mark.m_Vertices = {x - edge, y - edge, x + edge, y - edge, x + edge, y + edge, x - edge, y + edge};
		m_wCanvas.SetDrawCommands(m_aCommands);
		m_wCanvas.SetOpacity(0.35 + 0.65 * Math.Min(1, 3 * stick.Length()));
		m_wCanvas.SetVisible(!GetGame().GetMenuManager().IsAnyMenuOpen());
	}

	protected bool Create()
	{
		SCR_HUDManagerComponent hud = SCR_HUDManagerComponent.Cast(GetGame().GetHUDManager());
		if (!hud)
			return false;
		m_wRoot = hud.CreateLayout(LAYOUT, EHudLayers.MEDIUM);
		if (!m_wRoot)
			return false;
		m_wCanvas = CanvasWidget.Cast(m_wRoot.FindAnyWidget("Canvas"));
		if (!m_wCanvas)
		{
			m_bFailed = true;
			return false;
		}
		return true;
	}

	protected void DrawCross(float size)
	{
		m_fSize = size;
		float half = size * 0.5;
		float gap = size * 0.1;
		m_aCommands.Clear();
		m_aMarks.Clear();
		// dark lines with light ones on them, seen against the sky and the cockpit
		for (int i = 0; i < 2; i++)
		{
			int color = ARGB(170, 0, 0, 0);
			float width = 5;
			if (i == 1)
			{
				color = ARGB(230, 255, 255, 255);
				width = 2;
			}
			m_aCommands.Insert(Line({0, half, half - gap, half}, color, width));
			m_aCommands.Insert(Line({half + gap, half, size, half}, color, width));
			m_aCommands.Insert(Line({half, 0, half, half - gap}, color, width));
			m_aCommands.Insert(Line({half, half + gap, half, size}, color, width));
			LineDrawCommand mark = Line({0, 0, 0, 0}, color, width);
			mark.m_bShouldEnclose = true;
			m_aCommands.Insert(mark);
			m_aMarks.Insert(mark);
		}
	}

	protected LineDrawCommand Line(array<float> points, int color, float width)
	{
		LineDrawCommand line = new LineDrawCommand();
		line.m_iColor = color;
		line.m_fWidth = width;
		line.m_fOutlineWidth = 0;
		line.m_Vertices = points;
		return line;
	}
}
