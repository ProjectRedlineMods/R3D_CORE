//! One cockpit screen that a R3D_ScopeScreenComponent draws on
class R3D_ScopeScreen
{
	string m_sSlot;
	int m_iPage = -1;		// drawn last
	CanvasWidget m_wCanvas;
	ref array<ref CanvasWidgetCommand> m_aCommands = {};
}

[ComponentEditorProps(category: "R3D/Cockpit", description: "Base for pictures drawn on R3D_MFDComponent screens")]
class R3D_ScopeScreenComponentClass : R3D_MFDTextComponentClass
{
}

//! Base for radar and map pictures on R3D_MFDComponent screens. Every screen has its own picture, so two pilots can have
//! different pages and ranges up. In the screen's layout: a CanvasWidget (m_sCanvas), shown only by the pages that use it
//! (R3D_MFDPage.m_sShow). A child class draws in DrawPicture(). Visual only and local; costs nothing while no such page is in view.
//! Colours are those of the C-130J's radar: white aircraft and lines on black.
class R3D_ScopeScreenComponent : R3D_MFDTextComponent
{
	[Attribute("", UIWidgets.EditBox, "Slots of the R3D_MFDComponent screens with such a page, space separated")]
	protected string m_sScreens;

	[Attribute("RadarScope", UIWidgets.EditBox, "Name of the CanvasWidget to draw on")]
	protected string m_sCanvas;

	[Attribute("512", UIWidgets.EditBox, "Width and height of it in the layout", params: "1 4096")]
	protected float m_fCanvasSize;

	[Attribute("0.75 0.8 0.8 1", UIWidgets.ColorPicker, "Colour of rings, lines and their labels")]
	protected ref Color m_ScaleColor;

	protected static const float STEP = 0.1;	// seconds between pictures
	protected static const int WHITE = 0xFFFFFFFF;
	protected static const float LETTERS = 0.045;	// height as a part of the canvas

	protected R3D_MFDComponent m_MFD;
	protected ref array<ref R3D_ScopeScreen> m_aScopes = {};
	protected array<ref CanvasWidgetCommand> m_aCommands;	// of the picture being drawn
	protected float m_fTime;
	protected float m_fNext;
	protected bool m_bWasDrawing;
	protected float m_fSize;		// of the canvas in pixels
	protected float m_fReach;		// pixels from the aircraft to full range
	protected float m_fMidX;
	protected float m_fMidY;

	//! Drawing commands of the last picture on this screen (for tests)
	int GetCommandCount(string slot)
	{
		foreach (R3D_ScopeScreen scope : m_aScopes)
		{
			if (scope.m_sSlot == slot)
				return scope.m_aCommands.Count();
		}
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTime += timeSlice;
		bool drawing = m_MFD.IsDrawing();
		if (m_fTime < m_fNext && drawing == m_bWasDrawing && !(drawing && IsPageNew()))
			return;
		m_bWasDrawing = drawing;
		m_fNext = m_fTime + STEP;
		if (!drawing)
		{
			foreach (R3D_ScopeScreen unseen : m_aScopes)
				Wipe(unseen);
			OnNothingShown();
			return;
		}
		m_fSize = GetGame().GetWorkspace().DPIScale(m_fCanvasSize);
		bool shown;
		foreach (R3D_ScopeScreen scope : m_aScopes)
		{
			scope.m_iPage = m_MFD.GetShownPage(scope.m_sSlot);
			if (!scope.m_wCanvas)
				scope.m_wCanvas = CanvasWidget.Cast(m_MFD.GetScreenWidget(scope.m_sSlot, m_sCanvas));	// null until the screens are set up
			if (!scope.m_wCanvas)
				continue;
			if (!scope.m_wCanvas.IsVisibleInHierarchy())
			{
				Wipe(scope);	// another page, or no power
				continue;
			}
			string page = m_MFD.GetPageName(scope.m_sSlot, scope.m_iPage);
			if (!IsMyPage(page))
				continue;
			shown = true;
			m_aCommands = scope.m_aCommands;
			m_aCommands.Clear();
			DrawPicture(owner, scope.m_sSlot, page);
			scope.m_wCanvas.SetDrawCommands(m_aCommands);
		}
		if (!shown)
			OnNothingShown();
	}

	//! Nothing old may show when the screen comes back
	protected void Wipe(R3D_ScopeScreen scope)
	{
		if (!scope.m_wCanvas || scope.m_aCommands.IsEmpty())
			return;
		scope.m_aCommands.Clear();
		scope.m_wCanvas.SetDrawCommands(scope.m_aCommands);
	}

	//! Another page came up on one of the screens: its picture can't wait for the next turn
	protected bool IsPageNew()
	{
		foreach (R3D_ScopeScreen scope : m_aScopes)
		{
			if (m_MFD.GetShownPage(scope.m_sSlot) != scope.m_iPage)
				return true;
		}
		return false;
	}

	//! Which pages it draws, when several components share a canvas
	protected bool IsMyPage(string page)
	{
		return true;
	}

	//! Fills m_aCommands
	protected void DrawPicture(IEntity owner, string slot, string page)
	{
	}

	//! None of its pages is in view
	protected void OnNothingShown()
	{
	}

	//------------------------------------------------------------------------------------------------
	//! Where the fan sits: the aircraft at the bottom in the middle, for an all round radar in the middle
	protected void PlaceFan(float side)
	{
		m_fMidX = m_fSize * 0.5;
		m_fMidY = m_fSize * 0.95;
		m_fReach = m_fSize * 0.88;
		if (side > 90)
		{
			m_fMidY = m_fSize * 0.5;
			m_fReach = m_fSize * 0.45;
		}
		else if (side > 30)
		{
			m_fReach = Math.Min(m_fReach, m_fSize * 0.47 / Math.Sin(side * Math.DEG2RAD));
		}
	}

	//! The search area as a fan, with four dashed rings and their distance in nautical miles
	protected void DrawFan(float side, float range)
	{
		int color = m_ScaleColor.PackToInt();
		for (int i = 1; i <= 4; i++)
			Ring(i * 0.25, side, range, color);
		if (side < 180)
		{
			Ray(-side, 0.05, 1, color);
			Ray(side, 0.05, 1, color);
		}
		Aircraft(m_fMidX, m_fMidY, 0, WHITE);
	}

	//! part: of the range shown
	protected void Ring(float part, float side, float range, int color)
	{
		float r = m_fReach * part;
		float step = 4 / part;	// dashes and gaps as long on every ring
		for (float a = -side; a < side; a += step * 2)
			Arc(r, a, Math.Min(a + step, side), color);
		float at = Math.Min(side, 150) * Math.DEG2RAD;
		string text = RangeText(range * part);
		// under the right edge of the fan, clear of it
		float x = Math.Min(m_fMidX + Math.Sin(at) * r, m_fSize - text.Length() * LETTERS * 0.55 * m_fSize);
		Text(text, x, m_fMidY - Math.Cos(at) * r + m_fSize * 0.02, color);
	}

	//! Compass marks outside the outer ring: every 10 degrees, the numbers of every 30 in tens, and a mark for the nose
	protected void HeadingMarks(float side, float heading)
	{
		int color = m_ScaleColor.PackToInt();
		for (int mark = 0; mark < 360; mark += 10)
		{
			float a = Math.Repeat(mark - heading + 180, 360) - 180;
			if (Math.AbsFloat(a) > side)
				continue;
			if (mark % 30 != 0)
			{
				Ray(a, 1, 1.025, color);
				continue;
			}
			Ray(a, 1, 1.05, color);
			string text = R3D_AircraftFlightData.Pad(mark / 10, 2);
			float r = m_fReach * 1.1;
			float x = m_fMidX + Math.Sin(a * Math.DEG2RAD) * r;
			float half = m_fSize * LETTERS * 0.55;
			if (x < half || x > m_fSize - half)
				continue;	// no room for it at the edge
			Text(text, x - half, m_fMidY - Math.Cos(a * Math.DEG2RAD) * r - m_fSize * LETTERS * 0.6, color);
		}
		array<float> nose = {m_fMidX, m_fMidY - m_fReach, m_fMidX - m_fSize * 0.018, m_fMidY - m_fReach - m_fSize * 0.035, m_fMidX + m_fSize * 0.018, m_fMidY - m_fReach - m_fSize * 0.035};
		Fill(nose, WHITE);
	}

	//! In nautical miles, with a decimal only when it needs one
	protected static string RangeText(float metres)
	{
		float miles = Math.Round(metres / R3D_MFDPage.NAUTICAL_MILE * 100) / 100;
		int decimals;
		if (Math.AbsFloat(miles - Math.Round(miles)) > 0.01)
			decimals = 1;
		if (Math.AbsFloat(miles * 10 - Math.Round(miles * 10)) > 0.1)
			decimals = 2;
		return miles.ToString(-1, decimals);
	}

	//! The aircraft seen from above. turn: degrees to the right, size: half its length as a part of the canvas, width: of the lines
	protected void Aircraft(float x, float y, float turn, int color, float size = 0.028, float width = 4)
	{
		float s = m_fSize * size;
		array<float> body = {0, -1, 0, 0.9};
		array<float> wing = {-0.9, -0.1, 0.9, -0.1};
		array<float> tail = {-0.4, 0.8, 0.4, 0.8};
		Line(Turned(body, x, y, s, turn), width, color, false);
		Line(Turned(wing, x, y, s, turn), width, color, false);
		Line(Turned(tail, x, y, s, turn), width, color, false);
	}

	protected array<float> Turned(array<float> shape, float x, float y, float size, float turn)
	{
		float c = Math.Cos(turn * Math.DEG2RAD) * size;
		float s = Math.Sin(turn * Math.DEG2RAD) * size;
		array<float> v = {};
		for (int i = 0; i + 1 < shape.Count(); i += 2)
		{
			v.Insert(x + shape[i] * c - shape[i + 1] * s);
			v.Insert(y + shape[i] * s + shape[i + 1] * c);
		}
		return v;
	}

	protected bool IsOnCanvas(float x, float y)
	{
		return x >= 0 && y >= 0 && x <= m_fSize && y <= m_fSize;
	}

	protected array<float> Corners(float x, float y, float r, int count, float first)
	{
		array<float> v = {};
		for (int i = 0; i < count; i++)
		{
			float a = (first + 360.0 * i / count) * Math.DEG2RAD;
			v.Insert(x + Math.Sin(a) * r);
			v.Insert(y - Math.Cos(a) * r);
		}
		return v;
	}

	//! Points on a circle around the aircraft, from one angle to another
	protected void ArcPoints(array<float> v, float r, float from, float to)
	{
		float steps = Math.Max(Math.Ceil(Math.AbsFloat(to - from) / 5), 1);
		for (int i = 0; i <= steps; i++)
		{
			float a = Math.Lerp(from, to, i / steps) * Math.DEG2RAD;
			v.Insert(m_fMidX + Math.Sin(a) * r);
			v.Insert(m_fMidY - Math.Cos(a) * r);
		}
	}

	protected void Arc(float r, float from, float to, int color)
	{
		array<float> v = {};
		ArcPoints(v, r, from, to);
		Line(v, 2, color, false);
	}

	//! A line away from the aircraft, from and to: parts of full range
	protected void Ray(float angle, float from, float to, int color)
	{
		float x = Math.Sin(angle * Math.DEG2RAD) * m_fReach;
		float y = Math.Cos(angle * Math.DEG2RAD) * m_fReach;
		array<float> v = {m_fMidX + x * from, m_fMidY - y * from, m_fMidX + x * to, m_fMidY - y * to};
		Line(v, 2, color, false);
	}

	protected void Line(array<float> vertices, float width, int color, bool closed)
	{
		LineDrawCommand line = new LineDrawCommand();
		line.m_iColor = color;
		line.m_fWidth = width;
		line.m_Vertices = vertices;
		line.m_bShouldEnclose = closed;
		m_aCommands.Insert(line);
	}

	protected void Fill(array<float> vertices, int color)
	{
		PolygonDrawCommand fill = new PolygonDrawCommand();
		fill.m_iColor = color;
		fill.m_Vertices = vertices;
		m_aCommands.Insert(fill);
	}

	//! x, y: its top left corner
	protected void Text(string text, float x, float y, int color)
	{
		TextDrawCommand command = new TextDrawCommand();
		command.m_iColor = color;
		command.m_Position = Vector(x, y, 0);
		command.m_sText = text;
		command.m_fSize = m_fSize * LETTERS;
		command.m_iFontPropertiesId = 0;
		m_aCommands.Insert(command);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_MFD = R3D_MFDComponent.Cast(owner.FindComponent(R3D_MFDComponent));
		array<string> slots = {};
		m_sScreens.Split(" ", slots, true);
		foreach (string slot : slots)
		{
			R3D_ScopeScreen scope = new R3D_ScopeScreen();
			scope.m_sSlot = slot;
			m_aScopes.Insert(scope);
		}
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_MFD || m_aScopes.IsEmpty() || !CanDraw(owner))
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//! Everything it needs is on the aircraft
	protected bool CanDraw(IEntity owner)
	{
		return true;
	}
}
