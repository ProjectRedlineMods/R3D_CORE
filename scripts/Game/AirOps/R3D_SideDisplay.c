//! Arma Reforger. Only the local occupant allocates a picture. The desk and
//! full-screen views share a layout, world camera, reticle and exposure.
class R3D_SideDisplay
{
	protected static const ResourceName VIDEO = "{6A3D516BE5ABF101}UI/layouts/Side/R3D_SideFull.layout";
	protected static const ResourceName DESK = "{6A3D516BE5ABF102}UI/layouts/Side/R3D_SideDesk.layout";
	protected static const ResourceName HDR = "{9DEECCABE8357209}Common/Postprocess/HDR.emat";
	protected static const ResourceName MONO = "{A68C509B19E2AD16}Common/Postprocess/R3D_SeekerColors.emat";
	protected static const ResourceName WHITE_HOT = "{6A3D516BE5ABF103}Common/Postprocess/R3D_SideWhite.emat";
	protected static const ResourceName BLACK_HOT = "{6A3D516BE5ABF104}Common/Postprocess/R3D_SideBlack.emat";
	protected static const int CAMERA = 9; // 6 seeker, 7 panel, 8 scopes
	protected static const int RATE = 30;
	protected static const int PAGE_RATE = 10;
	protected static const int MIN_PIXELS = 589824; // As for R3D_SeekerScreenComponent

	protected Widget m_wRoot;
	protected RenderTargetWidget m_wPicture;
	protected CanvasWidget m_wVideo;
	protected CanvasWidget m_wPage;
	protected RTTextureWidget m_wOptics;
	protected RTTextureWidget m_wAux;
	protected IEntity m_Left;
	protected IEntity m_Right;
	protected IEntity m_Aircraft;
	protected ref R3D_SideScope m_Optics = new R3D_SideScope();
	protected ref R3D_SideAux m_Page = new R3D_SideAux();
	protected bool m_bFull;
	protected int m_iSeat = -1;
	protected int m_iMode = -1;
	protected float m_fOverlay;
	protected float m_fPage;
	protected float m_fRetry;

	void Update(R3D_SideStationComponent station, float dt)
	{
		if (System.IsConsoleApp() || !station || !station.GetOwner() || station.Seat() < 0)
		{
			Close();
			return;
		}
		if (m_iSeat != station.Seat() || m_bFull != station.Full())
		{
			Close();
			m_iSeat = station.Seat();
			m_bFull = station.Full();
			m_fRetry = 0;
		}
		if (!m_wRoot)
		{
			m_fRetry -= dt;
			if (m_fRetry > 0)
				return;
			if (!Open(station))
			{
				Close();
				m_fRetry = 3;
				Print("R3D_SideDisplay could not open the station layout or its panes", LogLevel.WARNING);
				return;
			}
		}

		WorkspaceWidget ws = GetGame().GetWorkspace();
		bool enough = ws.GetWidth() * ws.GetHeight() >= MIN_PIXELS;
		if (m_wPicture.IsVisible() != enough)
			m_wPicture.SetVisible(enough);
		if (enough)
			Place(station);
		m_fOverlay -= dt;
		if (m_fOverlay <= 0)
		{
			m_fOverlay = 1.0 / RATE;
			m_Optics.Draw(station, m_wVideo, enough);
		}
		m_fPage -= dt;
		if (m_wPage && m_fPage <= 0)
		{
			m_fPage = 1.0 / PAGE_RATE;
			m_Page.Draw(station, m_wPage);
		}
	}

	protected bool Open(R3D_SideStationComponent station)
	{
		m_Aircraft = station.GetOwner();
		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (!ws)
			return false;
		Widget video;
		if (m_bFull)
		{
			video = ws.CreateWidgets(VIDEO);
			m_wRoot = video;
			if (video)
				video.SetZOrder(30);
		}
		else
		{
			m_wRoot = ws.CreateWidgets(DESK);
			if (!m_wRoot)
				return false;
			m_wOptics = RTTextureWidget.Cast(m_wRoot.FindAnyWidget("Optics"));
			m_wAux = RTTextureWidget.Cast(m_wRoot.FindAnyWidget("Page"));
			if (!m_wOptics || !m_wAux)
				return false;
			m_wPage = CanvasWidget.Cast(m_wAux.FindAnyWidget("Overlay"));
			if (!m_wPage || !station.m_aScreens || !station.m_aScreens.IsIndexValid(2 * m_iSeat + 1) || station.m_sScreenPane.IsEmpty())
				return false;
			Resource prefab = Resource.Load(station.m_sScreenPane);
			if (!prefab || !prefab.IsValid())
				return false;
			m_Left = Pane(prefab, station.m_aScreens[2 * m_iSeat]);
			m_Right = Pane(prefab, station.m_aScreens[2 * m_iSeat + 1]);
			if (!m_Left || !m_Right)
				return false;
			video = ws.CreateWidgets(VIDEO, m_wOptics);
			if (m_iSeat == 1)
				m_Page.OpenMap(m_wAux.FindAnyWidget("Map"));
			Bind(m_wOptics, m_Left, RATE);
			Bind(m_wAux, m_Right, PAGE_RATE);
		}
		if (!video)
			return false;
		m_wVideo = CanvasWidget.Cast(video.FindAnyWidget("Overlay"));
		m_wPicture = RenderTargetWidget.Cast(video.FindAnyWidget("Picture"));
		if (!m_wVideo || !m_wPicture)
			return false;

		BaseWorld world = m_Aircraft.GetWorld();
		world.SetCameraType(CAMERA, CameraType.PERSPECTIVE);
		world.SetCameraNearPlane(CAMERA, 0.45);
		world.SetCameraFarPlane(CAMERA, 12000);
		world.SetCameraPostProcessEffect(CAMERA, 16, PostProcessEffectType.HDR, HDR);
		Place(station);
		m_wPicture.SetWorld(world, CAMERA);
		m_wPicture.SetResolutionScale(1, 1);
		m_wPicture.SetMaxFPS(RATE);
		m_fOverlay = 0;
		m_fPage = 0;
		if (System.IsCLIParam("r3dStationView") || System.IsCLIParam("r3dSeats") || System.IsCLIParam("r3dStationTest"))
			PrintFormat("R3DSCREEN seat=%1 full=%2 camera=%3 fps=%4 desk=%5", m_iSeat + 1, m_bFull, CAMERA, m_wPicture.GetMaxFPS(), m_wPage != null);
		return true;
	}

	protected IEntity Pane(Resource prefab, vector centre)
	{
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		m_Aircraft.GetWorldTransform(sp.Transform);
		IEntity pane = GetGame().SpawnEntityPrefabLocal(prefab, m_Aircraft.GetWorld(), sp);
		if (!pane)
			return null;
		m_Aircraft.AddChild(pane, -1, EAddChildFlags.AUTO_TRANSFORM);
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		mat[3] = centre;
		pane.SetLocalTransform(mat);
		pane.Update();
		return pane;
	}

	protected void Bind(RTTextureWidget texture, IEntity pane, int fps)
	{
		texture.SetResolutionScale(1);
		texture.SetMaxFPS(fps);
		texture.SetRenderTarget(pane);
	}

	protected void Place(R3D_SideStationComponent station)
	{
		BaseWorld world = m_Aircraft.GetWorld();
		vector dir = station.Direction();
		if (dir.LengthSq() < 0.9)
			return;
		vector up = vector.Up;
		if (Math.AbsFloat(dir[1]) > 0.99999)
			up = vector.Forward;
		vector mat[4];
		Math3D.DirectionAndUpMatrix(dir, up, mat);
		mat[3] = station.Eye();
		world.SetCameraEx(CAMERA, mat);
		world.SetCameraVerticalFOV(CAMERA, station.Fov());
		if (station.Mode() == m_iMode)
			return;
		m_iMode = station.Mode();
		ResourceName color, heat;
		if (m_iMode > 0)
		{
			color = MONO;
			heat = WHITE_HOT;
			if (m_iMode == 2)
				heat = BLACK_HOT;
		}
		world.SetCameraPostProcessEffect(CAMERA, 4, PostProcessEffectType.ThermalImaging, heat);
		world.SetCameraPostProcessEffect(CAMERA, 5, PostProcessEffectType.Colors, color);
	}

	protected void Unbind(RTTextureWidget texture, IEntity pane)
	{
		if (!pane || pane.IsDeleted())
			return;
		if (texture)
			texture.RemoveRenderTarget(pane);
		delete pane;
	}

	void Close()
	{
		if (m_wPicture && GetGame() && GetGame().GetWorld())
		{
			BaseWorld world = GetGame().GetWorld();
			world.SetCameraHDRBrightness(CAMERA, -1);
			world.SetCameraPostProcessEffect(CAMERA, 4, PostProcessEffectType.ThermalImaging, string.Empty);
			world.SetCameraPostProcessEffect(CAMERA, 5, PostProcessEffectType.Colors, string.Empty);
			world.SetCameraPostProcessEffect(CAMERA, 16, PostProcessEffectType.HDR, string.Empty);
		}
		m_Page.CloseMap(m_Aircraft);
		Unbind(m_wOptics, m_Left);
		Unbind(m_wAux, m_Right);
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
		m_wPicture = null;
		m_wVideo = null;
		m_wPage = null;
		m_wOptics = null;
		m_wAux = null;
		m_Left = null;
		m_Right = null;
		m_Aircraft = null;
		m_iMode = -1;
	}
}

//! Instruments use a 904 x 512 design grid. Commands use pixels and the widget
//! keeps only a pointer to the list. Each canvas needs its own persistent list.
class R3D_SideCanvas
{
	protected ref array<ref CanvasWidgetCommand> m_aInk = {};
	protected int m_iWhite, m_iGreen, m_iMuted, m_iRule, m_iDark, m_iWarn;
	protected float m_fScale, m_fX, m_fY;
	protected bool m_bTexture;
	protected string m_sAll, m_sNext;

	//! Resolve the keyboard hints when this occupant first sees the page.
	protected string KeyLabel(string action, string fallback)
	{
		array<string> keys = {};
		array<BaseContainer> filters = {};
		if (!GetGame().GetInputManager().GetActionKeybinding(action, keys, filters, EInputDeviceType.KEYBOARD))
			return fallback;
		foreach (string key : keys)
		{
			if (key.StartsWith("keyboard:KC_") && key.Length() > 12)
				return key.Substring(12, key.Length() - 12);
		}
		return fallback;
	}

	protected void Split(R3D_SideStationComponent station, float y)
	{
		if (m_sAll.IsEmpty())
		{
			m_sAll = KeyLabel("R3D_SideAll", "4");
			m_sNext = KeyLabel("R3D_SideNext", "5");
		}
		int seat = station.Seat();
		string assignment = station.SlotName(0);
		string option = "AVAILABLE";
		int color = m_iGreen;
		if (seat == 1)
			assignment = station.SlotName(1) + " / " + station.SlotName(2);
		if (station.All(seat))
		{
			assignment = station.SlotName(0) + " / " + station.SlotName(1) + " / " + station.SlotName(2);
			option = "ON";
		}
		else if (station.Manned(1 - seat))
		{
			option = "UNAVAILABLE";
			color = m_iMuted;
		}
		Label(28, y, assignment, m_iMuted, 15);
		Label(452, y, "[" + m_sAll + "] OPERATE ALL THREE   " + option, color, 15, 0.5);
		Label(876, y, "[" + m_sNext + "] NEXT SYSTEM", m_iWhite, 15, 1);
	}

	protected int ColorOf(int r, int g, int b, int a = 255)
	{
		Color color = Color.FromRGBA(r, g, b, a);
		if (m_bTexture)
			color.SRGBToLinear();
		return color.PackToInt();
	}

	protected void Begin(bool full, CanvasWidget canvas)
	{
		m_aInk.Clear();
		m_bTexture = !full;
		m_iWhite = ColorOf(210, 220, 214);
		m_iGreen = ColorOf(142, 208, 168);
		m_iMuted = ColorOf(119, 159, 144);
		m_iRule = ColorOf(58, 92, 82);
		m_iDark = ColorOf(8, 15, 15, 204);
		m_iWarn = ColorOf(241, 204, 120);
		WorkspaceWidget ws = GetGame().GetWorkspace();
		m_fX = 0;
		m_fY = 0;
		m_fScale = ws.DPIScale(512) / 512;
		if (full)
		{
			float w, h;
			canvas.GetScreenSize(w, h);
			if (w < 1 || h < 1)
			{
				w = ws.GetWidth();
				h = ws.GetHeight();
			}
			m_fScale = Math.Min(w / 904, h / 512);
			m_fX = (w - 904 * m_fScale) * 0.5;
			m_fY = (h - 512 * m_fScale) * 0.5;
		}
	}

	protected void Line(array<float> coords, int color, float width = 1.5, bool closed = false, bool edge = false)
	{
		for (int i = 0; i < coords.Count(); i += 2)
		{
			coords[i] = m_fX + coords[i] * m_fScale;
			coords[i + 1] = m_fY + coords[i + 1] * m_fScale;
		}
		width = Math.Max(1, width * m_fScale);
		if (edge)	// a wider dark line below: the outline of a LineDrawCommand hides the line itself on a screen texture
			Stroke(coords, m_iDark, width + 2 * Math.Max(1, m_fScale), closed);
		Stroke(coords, color, width, closed);
	}

	protected void Stroke(array<float> coords, int color, float width, bool closed)
	{
		LineDrawCommand pen = new LineDrawCommand();
		pen.m_Vertices = coords;
		pen.m_iColor = color;
		pen.m_fWidth = width;
		pen.m_bShouldEnclose = closed;
		m_aInk.Insert(pen);
	}

	protected void Rect(float x, float y, float w, float h, int color)
	{
		float l = m_fX + m_fScale * x;
		float t = m_fY + m_fScale * y;
		float r = l + w * m_fScale;
		float b = t + h * m_fScale;
		PolygonDrawCommand fill = new PolygonDrawCommand();
		fill.m_Vertices = {l, t, r, t, r, b, l, b};
		fill.m_iColor = color;
		m_aInk.Insert(fill);
	}

	//! Anchor 0 left, 0.5 centre, 1 right. Roboto Mono uses a 0.6-em advance.
	protected void Label(float x, float y, string text, int color, float size = 18, float anchor = 0)
	{
		TextDrawCommand pen = new TextDrawCommand();
		pen.m_iColor = color;
		pen.m_Position = Vector(m_fX + (x - anchor * text.Length() * size * 0.6) * m_fScale, m_fY + (y - size * 0.58) * m_fScale, 0);
		pen.m_sText = text;
		pen.m_iFontPropertiesId = 0;
		pen.m_fSize = size * m_fScale;
		m_aInk.Insert(pen);
	}

	protected string Heading(float angle)
	{
		int n = Math.Round(Math.Repeat(angle, 360));
		if (n == 360)
			n = 0;
		if (n < 10)
			return "00" + n.ToString();
		if (n < 100)
			return "0" + n.ToString();
		return n.ToString();
	}
}

class R3D_SideScope : R3D_SideCanvas
{
	void Draw(R3D_SideStationComponent station, CanvasWidget canvas, bool picture)
	{
		Begin(station.Full(), canvas);
		IEntity aircraft = station.GetOwner();
		int seat = station.Seat();
		int choice = station.Choice(seat);
		vector sight = aircraft.VectorToLocal(station.Direction());
		float az = Math.Atan2(sight[0], sight[2]) * Math.RAD2DEG;
		float el = Math.Asin(Math.Clamp(sight[1], -1, 1)) * Math.RAD2DEG;
		vector aim = station.Aim(seat);
		string range = "----";
		if (aim != vector.Zero)
			range = Math.Round(vector.Distance(station.Eye(), aim)).ToString();
		string mode = "DAY";
		if (station.Mode() == 1)
			mode = "WHT HOT";
		if (station.Mode() == 2)
			mode = "BLK HOT";
		string stabilised = "STAB";
		if (station.Locked(seat))
			stabilised = "LOCK";

		if (!station.Full())
			Rect(0, 0, 904, 512, ColorOf(0, 0, 0, 96)); // the pane glows brighter than the full view
		Rect(14, 10, 199, 54, m_iDark);
		Rect(691, 10, 199, 54, m_iDark);
		Label(25, 25, station.SensorName(seat) + "   FOV " + Math.Round(station.Fov()).ToString(), m_iWhite);
		Label(25, 49, stabilised, m_iGreen);
		Label(201, 49, mode, m_iWhite, 17, 1);
		Label(703, 25, "HDG", m_iMuted);
		Label(703, 49, "MSL", m_iMuted);
		Label(878, 25, Heading(aircraft.GetYawPitchRoll()[0]), m_iWhite, 18, 1);
		vector p = aircraft.GetOrigin();
		Label(878, 49, Math.Round(p[1]).ToString() + " M", m_iWhite, 18, 1);
		Scales(az, el);
		Reticle(station.Locked(seat));
		Footer(station, choice, range);
		int turn;
		if (choice >= 0)
			turn = station.Turn(choice);
		if (station.AtLimit())
		{
			Rect(376, 94, 152, 28, m_iDark);
			Label(452, 108, "SENSOR LIMIT", m_iWarn, 17, 0.5);
			if (turn == 0 && Math.AbsFloat(az) > 90)
			{
				turn = 1;
				if (az < 0)
					turn = -1;
			}
		}
		if (turn != 0)
		{
			float x = 452 + 281 * turn;
			Rect(x - 49, 236, 98, 40, m_iDark);
			Line({x - turn * 33, 256, x + turn * 33, 256}, m_iWarn, 3);
			Line({x + turn * 19, 244, x + turn * 33, 256, x + turn * 19, 268}, m_iWarn, 3);
			Rect(x - 49, 276, 98, 24, m_iDark);
			Label(x, 288, "TURN", m_iWarn, 15, 0.5);
		}
		string info = station.Message();
		if (!picture)
			info = "DISPLAY TOO SMALL";
		if (!info.IsEmpty())
		{
			float sz = Math.Min(17, 1270.0 / info.Length());
			float w = info.Length() * sz * 0.6 + 28;
			Rect(452 - w * 0.5, 382, w, 31, m_iDark);
			Label(452, 398, info, m_iWarn, sz, 0.5);
		}
		canvas.SetDrawCommands(m_aInk);
	}

	protected void Scales(float az, float el)
	{
		Rect(270, 10, 364, 62, m_iDark);
		float centre = Math.Round(az / 5) * 5;
		for (int i = -13; i <= 13; i++)
		{
			float x = 452 + (centre + i - az) * 13;
			if (x < 291 || x > 613)
				continue;
			if (i % 5 == 0)
			{
				Label(x, 22, Heading(centre + i), m_iWhite, 14, 0.5);
				Line({x, 31, x, 43}, m_iWhite);
			}
			else
				Line({x, 37, x, 43}, m_iWhite);
		}
		Line({446, 52, 452, 45, 458, 52}, m_iGreen, 2);
		Label(452, 61, "AZ  " + az.ToString(-1, 1), m_iGreen, 15, 0.5);
		Rect(14, 134, 65, 244, m_iDark);
		Label(46, 149, "EL", m_iMuted, 15, 0.5);
		for (int j = -7; j <= 7; j++)
		{
			float y = 256 + j * 13;
			if (j % 5 == 0)
				Line({47, y, 64, y}, m_iWhite);
			else
				Line({51, y, 58, y}, m_iWhite);
		}
		Line({27, 250, 39, 256, 27, 262}, m_iGreen, 2);
		Label(46, 363, el.ToString(-1, 1), m_iGreen, 15, 0.5);
	}

	protected void Reticle(bool locked)
	{
		Rect(451, 255, 2, 2, m_iGreen);
		for (int side = -1; side <= 1; side += 2)
		{
			Line({452 + 12 * side, 256, 452 + 48 * side, 256}, m_iWhite, 1.5, false, true);
			Line({452, 256 + 12 * side, 452, 256 + 48 * side}, m_iWhite, 1.5, false, true);
			for (int sign = -1; sign <= 1; sign += 2)
			{
				float x = 452 + 108 * side;
				float y = 256 + 78 * sign;
				Line({x - 19 * side, y, x, y, x, y - 17 * sign}, m_iWhite, 1.4, false, true);
			}
		}
		if (locked)
			Line({423, 227, 481, 227, 481, 285, 423, 285}, m_iGreen, 2, true, true);
	}

	protected void Footer(R3D_SideStationComponent station, int choice, string range)
	{
		Rect(14, 414, 876, 28, m_iDark);
		Split(station, 428);
		Rect(14, 443, 876, 59, m_iDark);
		Label(27, 460, "RANGE", m_iMuted, 16);
		Label(27, 485, range + " M", m_iWhite, 19);
		if (choice < 0)
		{
			Label(452, 472, "NO SYSTEM SELECTED", m_iGreen, 18, 0.5);
			return;
		}
		Label(207, 460, station.SlotName(choice), m_iGreen, 17);
		Label(207, 485, station.Rounds(choice).ToString() + " LEFT", m_iWhite, 18);
		string state = station.State(choice);
		int tint = m_iWhite;
		if (state == "READY")
			tint = m_iGreen;
		else if (state != "FOLLOWING")
			tint = m_iWarn;
		Label(452, 472, state, tint, 20, 0.5);
		float travel = station.FlightTime(choice);
		float left = station.Countdown(choice);
		Label(638, 460, "TOF", m_iMuted, 16);
		Label(638, 485, travel.ToString(-1, 1) + " S", m_iWhite, 18);
		Label(876, 460, "ARRIVAL", m_iMuted, 16, 1);
		if (left > 0)
			Label(876, 485, left.ToString(-1, 1) + " S", m_iGreen, 18, 1);
		else
			Label(876, 485, "--", m_iWhite, 18, 1);
	}
}

//! Right-hand page. The game owns a single map. Leave it to the player
//! while their normal map is open and keep the navigation overlay running.
class R3D_SideAux : R3D_SideCanvas
{
	protected static const ResourceName MAP_LAYOUT = "{0651202E9F2646DE}UI/layouts/Map/Map.layout";
	protected static const float MAP_TOP = 48;		// the map shows between the two bars
	protected static const float MAP_BOTTOM = 464;
	protected static const float MAP_LEAST = 750;	// metres it has to hold, however close the target is
	protected static const float MAP_MOST = 0.6;	// of the terrain's shorter side, so never all of it
	protected CanvasWidget m_wMap;
	protected bool m_bMapOpen;

	void OpenMap(Widget holder)
	{
		SCR_MapEntity atlas = SCR_MapEntity.GetMapInstance();
		if (!holder || !atlas)
			return;
		Widget root = GetGame().GetWorkspace().CreateWidgets(MAP_LAYOUT, holder);
		if (!root)
			return;
		FrameSlot.SetAnchorMin(root, 0, 0);
		FrameSlot.SetAnchorMax(root, 1, 1);
		FrameSlot.SetOffsets(root, 0, 0, 0, 0);
		m_wMap = CanvasWidget.Cast(root.FindAnyWidget(SCR_MapConstants.MAP_WIDGET_NAME));
		if (!m_wMap)
		{
			root.RemoveFromHierarchy();
			return;
		}
		// Keep only the map canvas and its parents, as on the cockpit map page.
		Widget keep = m_wMap;
		while (keep && keep != root)
		{
			Widget parent = keep.GetParent();
			Widget child = parent.GetChildren();
			while (child)
			{
				Widget next = child.GetSibling();
				if (child != keep)
					child.RemoveFromHierarchy();
				child = next;
			}
			keep = parent;
		}
		m_wMap.SetSizeInUnits(atlas.R3D_GetMapSize());
	}

	void CloseMap(IEntity aircraft)
	{
		if (m_bMapOpen && GetGame() && aircraft)
		{
			SCR_MapEntity atlas = SCR_MapEntity.GetMapInstance();
			if (atlas)
				atlas.R3D_CloseCockpit(aircraft);
		}
		m_wMap = null;
		m_bMapOpen = false;
	}

	void Draw(R3D_SideStationComponent station, CanvasWidget canvas)
	{
		Begin(false, canvas);
		if (station.Seat() == 0)
			Systems(station);
		else
			Navigation(station);
		canvas.SetDrawCommands(m_aInk);
	}

	protected void Systems(R3D_SideStationComponent station)
	{
		Label(32, 32, "SIDE SYSTEMS", m_iWhite, 23);
		Label(872, 32, "STATUS   1/1", m_iGreen, 18, 1);
		Line({32, 58, 872, 58}, m_iRule);
		Label(49, 91, "SLOT", m_iMuted, 17);
		Label(204, 91, "STATE", m_iMuted, 17);
		Label(551, 91, "CONTROL", m_iMuted, 17);
		Label(853, 91, "ROUNDS", m_iMuted, 17, 1);
		for (int i = 0; i < 5; i++)
		{
			float y = 142 + i * 62;
			int holder;
			string status;
			if (i < 3)
			{
				holder = station.Holder(i);
				status = station.State(i);
				Label(853, y, station.Rounds(i).ToString(), m_iWhite, 21, 1);
			}
			else
			{
				y += 18;
				holder = i - 3;
				status = "STAB";
				if (!station.Manned(holder))
				{
					holder = -1;
					status = "AUTO";
				}
				else if (station.Locked(holder))
					status = "LOCKED";
			}
			int tint = m_iWhite;
			if (holder >= 0)
				tint = m_iGreen;
			if (status == "BLOCKED" || status == "FRIENDLIES NEAR" || status == "LIMIT" || status == "EMPTY")
				tint = m_iWarn;
			string who = "AUTO";
			if (holder == 0)
				who = "OPERATOR 1";
			else if (holder == 1)
				who = "OPERATOR 2";
			else if (status == "IDLE" || status == "OFF")
				who = "FREE";
			Line({46, y - 30, 857, y - 30}, m_iRule, 1);
			if (holder == station.Seat())
				Line({34, y - 12, 34, y + 12}, m_iGreen, 4);
			Label(49, y, station.SlotName(i), m_iWhite, 21);
			Label(204, y, status, tint, 20);
			Label(551, y, who, m_iWhite, 19);
		}
		Line({32, 453, 872, 453}, m_iRule);
		Split(station, 481);
	}

	//! The map fills the page from edge to edge and is always only a part of the terrain. It holds the orbit's centre,
	//! or what the operator aims at, and the aircraft if there is room; what is beyond its edge gets an arrow there.
	protected void Navigation(R3D_SideStationComponent station)
	{
		IEntity plane = station.GetOwner();
		vector position = plane.GetOrigin();
		float radius = station.Radius();
		vector target = position;
		if (radius > 0)
			target = station.Orbit();
		else if (station.Aim(station.Seat()) != vector.Zero)
			target = station.Aim(station.Seat());
		float span = Math.Max(MAP_LEAST, Math.Max(radius, vector.DistanceXZ(position, target)));
		float across = Math.Ceil(span / 250) * 250 * 1.1 * 904 / (MAP_BOTTOM - MAP_TOP);
		SCR_MapEntity atlas = SCR_MapEntity.GetMapInstance();
		if (atlas)
			atlas.R3D_KeepOnTerrain(target, across, 512.0 / 904, MAP_MOST);	// the width first: it limits how far the middle goes
		vector middle = target;
		float reach = across * 0.4;
		middle[0] = middle[0] + Math.Clamp((position[0] - target[0]) * 0.5, -reach, reach);
		reach *= (MAP_BOTTOM - MAP_TOP) / 904;
		middle[2] = middle[2] + Math.Clamp((position[2] - target[2]) * 0.5, -reach, reach);
		if (atlas)
			middle = atlas.R3D_KeepOnTerrain(middle, across, 512.0 / 904, MAP_MOST);
		float scale = 904.0 / across;
		m_bMapOpen = m_wMap && atlas && atlas.R3D_OpenCockpit(plane);
		if (m_wMap)
			m_wMap.SetVisible(m_bMapOpen);
		if (m_bMapOpen)
			atlas.R3D_ShowCockpit(m_wMap, middle, across);
		Rect(0, 0, 904, 512, ColorOf(8, 21, 21, 222));

		if (radius > 0)
		{
			float cx = 452 + (target[0] - middle[0]) * scale;
			float cy = 256 - (target[2] - middle[2]) * scale;
			array<float> ring = {};
			for (int j = 0; j < 72; j++)
			{
				float a = j * Math.PI2 / 72;
				ring.Insert(cx + Math.Sin(a) * scale * radius);
				ring.Insert(cy - Math.Cos(a) * scale * radius);
			}
			Line(ring, m_iGreen, 2, true, true);
			Line({cx - 10, cy, cx + 10, cy}, m_iWhite);
			Line({cx, cy - 10, cx, cy + 10}, m_iWhite);
		}

		float ox = 452 + (target[0] - middle[0]) * scale;
		float oy = 256 - (target[2] - middle[2]) * scale;
		float x = 452 + (position[0] - middle[0]) * scale;
		float y = 256 - (position[2] - middle[2]) * scale;
		vector nose = plane.GetTransformAxis(2);
		float yaw = Math.Atan2(nose[0], nose[2]);
		float dx = Math.Sin(yaw);
		float dy = -Math.Cos(yaw);
		if (OnMap(x, y))
			Line({x + 17 * dx, y + 17 * dy, x - 11 * dx - 10 * dy, y - 11 * dy + 10 * dx, x - 5 * dx, y - 5 * dy, x - 11 * dx + 10 * dy, y - 11 * dy - 10 * dx}, m_iWhite, 2.4, true, true);
		else
			Edge(ox, oy, x, y, m_iWhite, "AIRCRAFT");
		for (int seat = 0; seat < 2; seat++)
		{
			vector point = station.Aim(seat);
			if (!station.Manned(seat) || point == vector.Zero)
				continue;
			float tx = 452 + (point[0] - middle[0]) * scale;
			float ty = 256 - (point[2] - middle[2]) * scale;
			int tint = m_iWhite;
			if (seat == station.Seat())
				tint = m_iGreen;
			Line({x, y, tx, ty}, tint, 1);
			if (!OnMap(tx, ty))
			{
				Edge(ox, oy, tx, ty, tint, station.SensorName(seat));
				continue;
			}
			float offset = seat * 2 - 1;
			float r = 6 + 4 * seat;
			Line({tx - r, ty - r, tx + r, ty - r, tx + r, ty + r, tx - r, ty + r}, tint, 1.5, true, true);
			Label(tx + 42 * offset, ty + 21 * offset, station.SensorName(seat), tint, 17, 0.5);
		}

		int bar = ColorOf(8, 15, 15);
		Rect(0, 0, 904, MAP_TOP, bar);
		Rect(0, MAP_BOTTOM, 904, 512 - MAP_BOTTOM, bar);
		Label(27, 24, "NAV", m_iWhite, 21);
		Label(877, 24, "NORTH UP", m_iMuted, 18, 1);
		if (radius > 0)
			Label(452, 24, "LEFT ORBIT   " + Math.Round(radius).ToString() + " M", m_iGreen, 19, 0.5);
		else
			Label(452, 24, "NO ORBIT", m_iGreen, 19, 0.5);
		float metres = 1000;
		while (metres * scale > 182)
			metres *= 0.5;
		float end = 28 + metres * scale;
		Line({28, 484, 28, 492, end, 492, end, 484}, m_iWhite);
		Label(end + 16, 488, Math.Round(metres).ToString() + " M", m_iWhite, 17);
		Label(876, 488, "HDG  " + Heading(yaw * Math.RAD2DEG), m_iGreen, 17, 1);
	}

	protected bool OnMap(float x, float y)
	{
		return x > 12 && x < 892 && y > MAP_TOP + 12 && y < MAP_BOTTOM - 12;
	}

	//! Arrow at the edge of the map towards a place beyond it, on the line to it from a place on the map
	protected void Edge(float fromX, float fromY, float x, float y, int tint, string name)
	{
		float dx = x - fromX;
		float dy = y - fromY;
		float length = Math.Sqrt(dx * dx + dy * dy);
		if (length < 1)
			return;
		float part = 1;
		if (dx != 0)
			part = Math.Min(part, (Math.Clamp(x, 22, 882) - fromX) / dx);
		if (dy != 0)
			part = Math.Min(part, (Math.Clamp(y, MAP_TOP + 22, MAP_BOTTOM - 22) - fromY) / dy);
		if (part < 0)
			return;
		x = fromX + dx * part;
		y = fromY + dy * part;
		dx /= length;
		dy /= length;
		Line({x + 15 * dx, y + 15 * dy, x - 13 * dx - 9 * dy, y - 13 * dy + 9 * dx, x - 7 * dx, y - 7 * dy, x - 13 * dx + 9 * dy, y - 13 * dy - 9 * dx}, tint, 2, true, true);
		float side = 1;
		if (x > 452)
			side = -1;
		Label(x + side * (26 + name.Length() * 5), y, name, tint, 17, 0.5);
	}
}
