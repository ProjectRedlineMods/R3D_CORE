//! One line of an MFD page: the text widget it goes in and what it shows.
//! Text may hold live fields in braces, replaced several times a second:
//!   {TIME} hh:mm:ss  {IAS} {GS} kt  {ALT} {RALT} ft  {VS} ft/min  {HDG} 000-359  {PITCH} {ROLL} deg
//!   {RPMn} % of max RPM  {NPn} prop RPM  {BLADEn} blade angle deg  {LOADn} prop load %  {ENGn} RUN/OFF  (n = engine 1..)
//!   {GEAR} DOWN/UP  {FLAPS} flap deflection deg  {PWR} {APU} ON/OFF  {SIG_Name} any vehicle signal
//! A field takes a decimal count after a colon, e.g. {VS:1}. A line starting with "!" blinks.
//! A tape label rounds down to a step and adds an offset, e.g. {IAS@10+20} (IAS 137: 150) or {ALT@100-200}.
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sWidget")]
class R3D_MFDLine
{
	[Attribute("", UIWidgets.EditBox, "Text widget name in the screen's layout, e.g. L1, R1, C0")]
	string m_sWidget;

	[Attribute("", UIWidgets.EditBox, "Text, with live fields such as {IAS} or {RPM1:0}; a leading ! blinks the line")]
	string m_sText;
}

enum R3D_EMFDGaugeMode
{
	ROTATE,		//!< rotation (deg) = offset + scale * value
	MOVE_X,		//!< x position = layout x + offset + scale * value
	MOVE_Y,		//!< y position = layout y + offset + scale * value
	HORIZON		//!< artificial horizon: rotated by -ROLL, moved scale px per degree of PITCH along its rotated vertical (field unused)
}

//! A widget of an MFD page moved or turned by a live value every frame: needles, tapes, compass cards, horizons.
//! Fields are those of R3D_MFDLine (numeric ones). With a modulo the value wraps first, which scrolls a repeating tape.
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sWidget")]
class R3D_MFDGauge
{
	[Attribute("", UIWidgets.EditBox, "Widget name in the screen's layout")]
	string m_sWidget;

	[Attribute("0", UIWidgets.ComboBox, "How the value drives the widget", "", ParamEnumArray.FromEnum(R3D_EMFDGaugeMode))]
	R3D_EMFDGaugeMode m_eMode;

	[Attribute("", UIWidgets.EditBox, "Field driving the widget, e.g. HDG, IAS, RPM1")]
	string m_sField;

	[Attribute("1", UIWidgets.EditBox, "Degrees or pixels per unit of the value (HORIZON: pixels per degree of pitch)")]
	float m_fScale;

	[Attribute("0", UIWidgets.EditBox, "Added degrees or pixels")]
	float m_fOffset;

	[Attribute("0", UIWidgets.EditBox, "Value wraps to 0..modulo before scaling (0: no wrap)")]
	float m_fModulo;

	[Attribute("0", UIWidgets.EditBox, "Value clamped to at least this (when min < max)")]
	float m_fMin;

	[Attribute("0", UIWidgets.EditBox, "Value clamped to at most this (when min < max)")]
	float m_fMax;

	Widget m_w;
	ImageWidget m_wImage;	// m_w as an image (only images rotate)
	float m_fBaseX;
	float m_fBaseY;
}

//! One page of an MFD screen: the text of each widget, and the gauges. Widgets of the layout not listed are left empty.
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sName")]
class R3D_MFDPage
{
	[Attribute("", UIWidgets.EditBox, "Page name (for page switching)")]
	string m_sName;

	[Attribute("", UIWidgets.Object, "Lines of the page")]
	ref array<ref R3D_MFDLine> m_aLines;

	[Attribute("", UIWidgets.Object, "Gauges of the page, updated every frame")]
	ref array<ref R3D_MFDGauge> m_aGauges;

	[Attribute("", UIWidgets.EditBox, "Widgets shown only on this page (comma separated), hidden on the screen's other pages")]
	string m_sShow;

	[Attribute("", UIWidgets.EditBox, "Ranges the crew can choose for a radar or map page, nautical miles, space separated, the shortest first. Empty: the page has none")]
	string m_sRanges;

	[Attribute("0", UIWidgets.EditBox, "Which of them it shows at first, from 0", params: "0 inf")]
	int m_iFirstRange;

	[Attribute("", UIWidgets.EditBox, "Pages with the same key show the same range. Empty: every screen has its own")]
	string m_sRangeKey;

	ref array<float> m_aRanges;		// metres, read from m_sRanges

	static const float NAUTICAL_MILE = 1852;

	array<float> GetRanges()
	{
		if (m_aRanges)
			return m_aRanges;
		m_aRanges = {};
		array<string> list = {};
		m_sRanges.Split(" ", list, true);
		foreach (string range : list)
		{
			if (range.ToFloat() > 0)
				m_aRanges.Insert(range.ToFloat() * NAUTICAL_MILE);
		}
		return m_aRanges;
	}
}

//! One MFD screen: a cockpit part in a slot whose material draws a render target ($rendertarget), and the layout
//! drawn onto it. The layout's RTTextureWidget (m_sRTWidget) sets the texture size; its text widgets are filled
//! from the current page.
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sSlot")]
class R3D_MFDScreen
{
	[Attribute("", UIWidgets.EditBox, "SlotManagerComponent slot holding the screen part, e.g. MFD_GS_1")]
	string m_sSlot;

	[Attribute("", UIWidgets.ResourceNamePicker, "Layout drawn onto the screen", "layout")]
	ResourceName m_sLayout;

	[Attribute("RTTexture0", UIWidgets.EditBox, "RTTextureWidget in the layout")]
	string m_sRTWidget;

	[Attribute("Content", UIWidgets.EditBox, "Widget holding everything shown with power on (hidden with power off, leaving the black background)")]
	string m_sContentWidget;

	[Attribute("Dimmer", UIWidgets.EditBox, "Black widget over everything, made opaque by 1 - brightness. Without it the content's opacity dims instead, which shows layered widgets through each other")]
	string m_sDimmerWidget;

	[Attribute("", UIWidgets.Object, "Pages; the first one is shown at start")]
	ref array<ref R3D_MFDPage> m_aPages;

	int m_iPage;
	int m_iSetPage;		// the crew's choice last followed (a page set by script stays until the next one)
	Widget m_wRoot;
	Widget m_wContent;
	Widget m_wDimmer;
	RTTextureWidget m_wRT;
	IEntity m_Screen;
	bool m_bFailed;	// layout or its RTTextureWidget missing: a prefab error, not tried again
	ref array<TextWidget> m_aTextWidgets = {};	// of the current page, in line order
	ref array<ref R3D_FlightText> m_aParsed = {};	// the current page's line texts, parsed once at BindPage
	float m_fNextText;	// time of this screen's next text update (screens take turns, see EOnFrame)
	ref array<TextWidget> m_aAllText = {};		// every text widget of the layout (cleared on page change)
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Live cockpit MFD screens: UI layouts drawn onto screen parts, with text updated from the flight data")]
class R3D_MFDComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Draws a UI layout onto each MFD screen part of the aircraft (screen material BCRMap "$rendertarget") and keeps its
//! text current from the aircraft's flight data, engines and signals. Visual only: nothing runs on a dedicated server.
//! Screens draw while the aircraft has electrical power (signal AircraftIsPowerOn) and the camera is within
//! m_fDrawDistance of the screens (RTTextureWidget.SetRenderTarget / RemoveRenderTarget); with power off they show black.
//! Each screen's text updates m_fUpdateRate times a second, the screens staggered so that no one frame refills them all.
class R3D_MFDComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.Object, "Screens")]
	protected ref array<ref R3D_MFDScreen> m_aScreens;

	[Attribute("8", UIWidgets.Slider, "Text updates per second, per screen", "1 30 1")]
	protected float m_fUpdateRate;

	[Attribute("4", UIWidgets.Slider, "Screens draw only while the camera is this close to the middle of the screens (m): in or at the cockpit", "1 200 0.5")]
	protected float m_fDrawDistance;

	[Attribute("30", UIWidgets.Slider, "Gauge (needle, tape, horizon) updates per second; each move redraws the screen", "10 120 1")]
	protected float m_fGaugeRate;

	[Attribute("0", UIWidgets.CheckBox, "Draw without electrical power (for testing)")]
	protected bool m_bIgnorePower;

	protected ref R3D_AircraftFlightData m_Data;
	protected float m_fNextGauges;
	protected float m_fTime;
	protected vector m_vScreensCentre;	// model space, middle of the bound screens (the draw distance is measured from it)
	protected bool m_bHasCentre;
	protected bool m_bBound;
	protected float m_fNextSetup;	// time of the next Setup while a screen is still unbound
	protected bool m_bDrawing;
	protected bool m_bAttached;	// render targets attached for the current m_bDrawing
	protected bool m_bPowered;
	protected float m_fBrightness = -1;	// last applied "MFDBrightness" (R3D_MFDBrightnessAction)
	protected SCR_DamageManagerComponent m_DamageManager;
	protected bool m_bWrecked;	// aircraft destroyed: screens hidden for good

	//------------------------------------------------------------------------------------------------
	//! The screens go with the aircraft's destruction (the wreck model has no cockpit). This is done here rather than
	//! by a damage manager on each screen part: a damage manager on the screen entity stops its "$rendertarget"
	//! material showing the layout, so the screens stay blank.
	protected bool CheckWrecked(IEntity owner)
	{
		if (m_bWrecked)
			return true;
		if (!m_DamageManager)
			m_DamageManager = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));
		if (!m_DamageManager || m_DamageManager.GetState() != EDamageState.DESTROYED)
			return false;

		m_bWrecked = true;
		foreach (R3D_MFDScreen s : m_aScreens)
		{
			if (s.m_wRT && s.m_Screen && m_bAttached && m_bDrawing)
				s.m_wRT.RemoveRenderTarget(s.m_Screen);
			if (s.m_Screen)
				s.m_Screen.ClearFlags(EntityFlags.VISIBLE, true);
		}
		m_bDrawing = false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !m_aScreens || m_aScreens.IsEmpty())
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_aScreens)
		{
			foreach (R3D_MFDScreen s : m_aScreens)
			{
				if (s.m_wRT && s.m_Screen && m_bAttached && m_bDrawing)
					s.m_wRT.RemoveRenderTarget(s.m_Screen);
				if (s.m_wRoot)
					s.m_wRoot.RemoveFromHierarchy();
				s.m_wRoot = null;
			}
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Shows page `page` (index into the screen's pages) on screen `screen`
	void SetPage(int screen, int page)
	{
		if (!m_aScreens.IsIndexValid(screen))
			return;
		R3D_MFDScreen s = m_aScreens[screen];
		if (!s.m_aPages || !s.m_aPages.IsIndexValid(page))
			return;
		s.m_iPage = page;
		BindPage(s);
		s.m_fNextText = 0;
	}

	//! Shows the next page of screen `screen`, wrapping round
	void NextPage(int screen)
	{
		if (!m_aScreens.IsIndexValid(screen) || !m_aScreens[screen].m_aPages || m_aScreens[screen].m_aPages.IsEmpty())
			return;
		SetPage(screen, (m_aScreens[screen].m_iPage + 1) % m_aScreens[screen].m_aPages.Count());
	}

	//! Signal of the airplane controller that holds the page of the screen in this slot (R3D_MFDPageAction)
	static string PageSignal(string slot)
	{
		return "MFDPage_" + slot;
	}

	static const int PAGE_STEP = 100;

	//! The page and, in hundreds, how often the crew has chosen: the same page chosen again counts as a new choice
	int GetPageChoice(string slot)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (!controller)
			return 0;
		return Math.Round(controller.GetSetSignal(PageSignal(slot), 0));
	}

	//! Signal value that chooses this page
	int NextPageChoice(string slot, int page)
	{
		return (GetPageChoice(slot) / PAGE_STEP + 1) % PAGE_STEP * PAGE_STEP + page;
	}

	//! The camera is near enough for the screens to be drawn
	bool IsDrawing()
	{
		return m_bDrawing;
	}

	//! The page the crew chose for the screen in this slot, the same on every machine
	int GetSetPage(string slot)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (!controller)
			return 0;
		return GetPageChoice(slot) % PAGE_STEP;
	}

	int GetPageCount(string slot)
	{
		int i = FindScreen(slot);
		if (i == -1 || !m_aScreens[i].m_aPages)
			return 0;
		return m_aScreens[i].m_aPages.Count();
	}

	string GetPageName(string slot, int page)
	{
		int i = FindScreen(slot);
		if (i == -1 || !m_aScreens[i].m_aPages || !m_aScreens[i].m_aPages.IsIndexValid(page))
			return "";
		return m_aScreens[i].m_aPages[page].m_sName;
	}

	//! The page this machine draws now: a moment behind the one the crew chose
	int GetShownPage(string slot)
	{
		int i = FindScreen(slot);
		if (i == -1)
			return 0;
		return m_aScreens[i].m_iPage;
	}

	//! A page of the screen in this slot, -1: the one the crew chose; null for none
	protected R3D_MFDPage FindPage(string slot, int page)
	{
		int i = FindScreen(slot);
		if (page == -1)
			page = GetSetPage(slot);
		if (i == -1 || !m_aScreens[i].m_aPages || !m_aScreens[i].m_aPages.IsIndexValid(page))
			return null;
		return m_aScreens[i].m_aPages[page];
	}

	//! Signal of the airplane controller that holds which range of that page is chosen (R3D_MFDRangeAction), "" for a page
	//! without ranges
	string RangeSignal(string slot)
	{
		return RangeSignalOf(slot, FindPage(slot, -1));
	}

	protected string RangeSignalOf(string slot, R3D_MFDPage page)
	{
		if (!page || page.GetRanges().IsEmpty())
			return "";
		if (page.m_sRangeKey.IsEmpty())
			return "MFDRange_" + slot + "_" + page.m_sName;
		return "MFDRange_" + page.m_sRangeKey;
	}

	//! Which of its ranges the page in this slot shows after a step by more or less; -1 when there is none
	int GetRangeIndex(string slot, int step = 0, int pageIndex = -1)
	{
		R3D_MFDPage page = FindPage(slot, pageIndex);
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (!page || !controller || page.GetRanges().IsEmpty())
			return -1;
		int last = page.GetRanges().Count() - 1;
		int now = Math.ClampInt(Math.Round(controller.GetSetSignal(RangeSignalOf(slot, page), page.m_iFirstRange)), 0, last);
		if (now + step < 0 || now + step > last)
			return -1;
		return now + step;
	}

	//! The range of a page in this slot (-1: the one the crew chose), metres, the same on every machine; 0 for a page without ranges
	float GetRange(string slot, int page = -1)
	{
		int i = GetRangeIndex(slot, 0, page);
		if (i == -1)
			return 0;
		return FindPage(slot, page).GetRanges()[i];
	}

	//! A widget of the screen in this slot, null until the screen is set up. The caller may draw on it (e.g. a CanvasWidget)
	Widget GetScreenWidget(string slot, string name)
	{
		int i = FindScreen(slot);
		if (i == -1 || !m_aScreens[i].m_wRoot)
			return null;
		return m_aScreens[i].m_wRoot.FindAnyWidget(name);
	}

	//! Shows the page the crew chose, when it is not shown yet
	protected void FollowSetPage(int screen)
	{
		R3D_MFDScreen s = m_aScreens[screen];
		if (!s.m_aPages || s.m_aPages.Count() < 2)
			return;
		int choice = GetPageChoice(s.m_sSlot);
		if (choice != s.m_iSetPage)
		{
			s.m_iSetPage = choice;
			SetPage(screen, choice % PAGE_STEP);
		}
	}

	//! One line describing the component and each screen (for tests and debugging)
	string DebugState()
	{
		vector cam[4];
		GetOwner().GetWorld().GetCurrentCamera(cam);
		vector centre = GetOwner().GetOrigin();
		if (m_bHasCentre)
			centre = GetOwner().CoordToParent(m_vScreensCentre);
		string s = string.Format("bound %1, drawing %2, power %3, camera %4 m from the screens, screens:", m_bBound, m_bDrawing, m_Data && m_Data.HasPower(), vector.Distance(cam[3], centre));
		foreach (R3D_MFDScreen sc : m_aScreens)
			s += string.Format(" %1[entity %2 layout %3 rt %4 texts %5 page %6]", sc.m_sSlot, sc.m_Screen != null, sc.m_wRoot != null, sc.m_wRT != null, sc.m_aAllText.Count(), sc.m_iPage);
		return s;
	}

	//! Index of the screen in slot `slot`, -1 if none
	int FindScreen(string slot)
	{
		foreach (int i, R3D_MFDScreen s : m_aScreens)
		{
			if (s.m_sSlot == slot)
				return i;
		}
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	protected void Setup(IEntity owner)
	{
		if (!m_Data)
			m_Data = new R3D_AircraftFlightData(owner);

		SlotManagerComponent slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
		bool all = true;
		foreach (R3D_MFDScreen s : m_aScreens)
		{
			if (s.m_wRT || s.m_bFailed)
				continue;
			EntitySlotInfo slot;
			if (slots)
				slot = slots.GetSlotByName(s.m_sSlot);
			if (!slot || !slot.GetAttachedEntity())
			{
				all = false;
				continue;
			}
			s.m_Screen = slot.GetAttachedEntity();
			s.m_wRoot = GetGame().GetWorkspace().CreateWidgets(s.m_sLayout);
			if (!s.m_wRoot)
			{
				Print("R3D_MFDComponent: cannot load layout " + s.m_sLayout, LogLevel.WARNING);
				s.m_bFailed = true;	// while another screen's part is still awaited Setup runs again: not this one
				continue;
			}
			s.m_wRT = RTTextureWidget.Cast(s.m_wRoot.FindAnyWidget(s.m_sRTWidget));
			if (!s.m_wRT)
			{
				Print("R3D_MFDComponent: no RTTextureWidget " + s.m_sRTWidget + " in " + s.m_sLayout, LogLevel.WARNING);
				// the layout is of no use without it: remove it, or each later Setup would create one more
				s.m_wRoot.RemoveFromHierarchy();
				s.m_wRoot = null;
				s.m_bFailed = true;
				continue;
			}
			s.m_wContent = s.m_wRoot.FindAnyWidget(s.m_sContentWidget);
			if (!s.m_sDimmerWidget.IsEmpty())
				s.m_wDimmer = s.m_wRoot.FindAnyWidget(s.m_sDimmerWidget);
			CollectText(s.m_wRoot, s.m_aAllText);
			BindPage(s);
			m_bAttached = false;	// attach the new screen's render target below
		}
		m_bBound = all;

		vector sum;
		int n;
		foreach (R3D_MFDScreen sc : m_aScreens)
		{
			if (!sc.m_Screen)
				continue;
			// the middle of the screen mesh: a screen part's origin may be the aircraft's, not the panel's
			vector mins, maxs;
			sc.m_Screen.GetBounds(mins, maxs);
			sum += ToModel(sc.m_Screen, owner, (mins + maxs) * 0.5);
			n++;
		}
		m_bHasCentre = n > 0;
		if (m_bHasCentre)
			m_vScreensCentre = sum / n;
	}

	//! A point of a child part (in its own space) in the aircraft's model space, from the local transforms of the
	//! parts between. (From world bounds it came out metres off on a machine receiving the aircraft in flight: the
	//! parts' world transforms lagged the moving aircraft, and the screens' draw distance was measured from there.)
	protected static vector ToModel(IEntity part, IEntity root, vector p)
	{
		IEntity e = part;
		while (e && e != root)
		{
			vector mat[4];
			e.ComputeLocalTransform(mat);
			p = p.Multiply4(mat);
			e = e.GetParent();
		}
		return p;
	}

	protected void CollectText(Widget w, array<TextWidget> into)
	{
		Widget c = w.GetChildren();
		while (c)
		{
			TextWidget t = TextWidget.Cast(c);
			if (t)
				into.Insert(t);
			CollectText(c, into);
			c = c.GetSibling();
		}
	}

	protected void BindPage(R3D_MFDScreen s)
	{
		if (!s.m_wRoot)
			return;
		foreach (TextWidget t : s.m_aAllText)
			t.SetText("");
		// a blinking line of the page being left may be in its hidden half: show its widget again, the next page may
		// use it for a line that does not blink (UpdateText only sets the visibility of blinking lines)
		foreach (int b, R3D_FlightText old : s.m_aParsed)
		{
			if (old.m_bBlink && s.m_aTextWidgets.IsIndexValid(b) && s.m_aTextWidgets[b])
				s.m_aTextWidgets[b].SetVisible(true);
		}
		s.m_aTextWidgets.Clear();
		s.m_aParsed.Clear();
		if (!s.m_aPages || !s.m_aPages.IsIndexValid(s.m_iPage))
			return;
		// page only widgets: hide every other page's, show this one's
		foreach (int p, R3D_MFDPage other : s.m_aPages)
			ShowWidgets(s.m_wRoot, other.m_sShow, false);
		R3D_MFDPage page = s.m_aPages[s.m_iPage];
		ShowWidgets(s.m_wRoot, page.m_sShow, true);

		foreach (R3D_MFDLine line : page.m_aLines)
		{
			s.m_aTextWidgets.Insert(TextWidget.Cast(s.m_wRoot.FindAnyWidget(line.m_sWidget)));
			s.m_aParsed.Insert(R3D_FlightText.Parse(line.m_sText));
		}
		if (!page.m_aGauges)
			return;
		foreach (R3D_MFDGauge g : page.m_aGauges)
		{
			if (g.m_w)
				continue;	// bound before: keep the layout position captured then
			g.m_w = s.m_wRoot.FindAnyWidget(g.m_sWidget);
			if (!g.m_w)
			{
				Print("R3D_MFDComponent: no gauge widget " + g.m_sWidget + " in " + s.m_sLayout, LogLevel.WARNING);
				continue;
			}
			g.m_wImage = ImageWidget.Cast(g.m_w);
			g.m_fBaseX = FrameSlot.GetPosX(g.m_w);
			g.m_fBaseY = FrameSlot.GetPosY(g.m_w);
		}
	}

	protected void ShowWidgets(Widget root, string names, bool show)
	{
		if (names.IsEmpty())
			return;
		array<string> list = {};
		names.Split(",", list, true);
		foreach (string n : list)
		{
			n.TrimInPlace();
			Widget w = root.FindAnyWidget(n);
			if (w)
				w.SetVisible(show);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateGauges(IEntity owner, R3D_MFDScreen s)
	{
		R3D_MFDPage page = s.m_aPages[s.m_iPage];
		if (!page.m_aGauges)
			return;
		vector ypr = owner.GetYawPitchRoll();
		foreach (R3D_MFDGauge g : page.m_aGauges)
		{
			if (!g.m_w)
				continue;
			if (g.m_eMode == R3D_EMFDGaugeMode.HORIZON)
			{
				float pitch = ypr[1];
				if (g.m_fMin < g.m_fMax)
					pitch = Math.Clamp(pitch, g.m_fMin, g.m_fMax);
				float shift = g.m_fScale * pitch;
				float roll = ypr[2] * Math.DEG2RAD;
				if (g.m_wImage)
					g.m_wImage.SetRotation(-ypr[2]);
				FrameSlot.SetPos(g.m_w, g.m_fBaseX + shift * Math.Sin(roll), g.m_fBaseY + g.m_fOffset + shift * Math.Cos(roll));
				continue;
			}
			bool ok;
			float v = m_Data.FieldValue(g.m_sField, ok);
			if (!ok)
				continue;
			if (g.m_fMin < g.m_fMax)
				v = Math.Clamp(v, g.m_fMin, g.m_fMax);
			if (g.m_fModulo > 0)
				v = Math.Mod(Math.Mod(v, g.m_fModulo) + g.m_fModulo, g.m_fModulo);
			float res = g.m_fOffset + g.m_fScale * v;
			switch (g.m_eMode)
			{
				case R3D_EMFDGaugeMode.ROTATE:
				{
					if (g.m_wImage)
						g.m_wImage.SetRotation(res);
					break;
				}
				case R3D_EMFDGaugeMode.MOVE_X: FrameSlot.SetPosX(g.m_w, g.m_fBaseX + res); break;
				case R3D_EMFDGaugeMode.MOVE_Y: FrameSlot.SetPosY(g.m_w, g.m_fBaseY + res); break;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		m_fTime += timeSlice;
		// a screen part not attached yet (or never): look again twice a second, not every frame
		// (and none is built for an aircraft nobody has been near: each has a layout and a picture of its own)
		if (!m_bBound && m_fTime >= m_fNextSetup)
		{
			m_fNextSetup = m_fTime + 0.5;
			if (m_Data || CameraNear(owner, BUILD_MARGIN))
				Setup(owner);
		}
		if (!m_Data)
			return;
		if (CheckWrecked(owner))
			return;

		bool draw = CameraNear(owner);
		// bind once when the camera comes near, unbind once when it leaves: rebinding every frame restarts the
		// render target and the text flickers in and out
		if (draw != m_bDrawing || !m_bAttached)
		{
			m_bDrawing = draw;
			int n = m_aScreens.Count();
			float period = 1 / Math.Max(m_fUpdateRate, 1);
			foreach (int si, R3D_MFDScreen s : m_aScreens)
			{
				// stagger the screens' text updates evenly over one update period
				s.m_fNextText = m_fTime + period * si / Math.Max(n, 1);
				if (!s.m_wRT || !s.m_Screen)
					continue;
				// draw the layout onto the screen part's "$rendertarget" material only while someone can see it
				if (draw)
					s.m_wRT.SetRenderTarget(s.m_Screen);
				else
					s.m_wRT.RemoveRenderTarget(s.m_Screen);
			}
			m_bAttached = true;
			m_fNextGauges = 0;
			m_fBrightness = -1;
			m_bPowered = !(m_bIgnorePower || m_Data.HasPower());	// apply the power state below
			m_Data.ResetHistory();	// not updated while the screens were not drawn
		}
		if (!m_bDrawing)
			return;
		m_Data.Update(timeSlice);	// {G}, {ACC} and their gauges need the velocity history

		// power: content shown or hidden on every screen the moment it changes
		bool powered = m_bIgnorePower || m_Data.HasPower();
		if (powered != m_bPowered)
		{
			m_bPowered = powered;
			foreach (R3D_MFDScreen ps : m_aScreens)
			{
				if (ps.m_wContent)
					ps.m_wContent.SetVisible(powered);
				ps.m_fNextText = 0;
			}
		}

		// gauges move smoothly (needles, tapes and horizon), at most m_fGaugeRate times a second
		if (m_bPowered && m_fTime >= m_fNextGauges)
		{
			m_fNextGauges = m_fTime + 1 / Math.Max(m_fGaugeRate, 1);
			foreach (R3D_MFDScreen gs : m_aScreens)
			{
				if (gs.m_wRoot && gs.m_aPages && gs.m_aPages.IsIndexValid(gs.m_iPage))
					UpdateGauges(owner, gs);
			}
		}

		// text: each screen on its own turn, so the screens' refills (and their redraws) fall in different frames
		bool brightnessChecked;
		bool blinkOn = Math.Mod(m_fTime, 1.0) < 0.6;
		float textPeriod = 1 / Math.Max(m_fUpdateRate, 1);
		foreach (int index, R3D_MFDScreen s : m_aScreens)
		{
			if (!s.m_wRoot || m_fTime < s.m_fNextText)
				continue;
			FollowSetPage(index);
			s.m_fNextText = Math.Max(s.m_fNextText + textPeriod, m_fTime);
			if (!brightnessChecked)
			{
				brightnessChecked = true;
				UpdateBrightness();
			}
			if (powered)
				UpdateText(s, blinkOn);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The panel lighting control dims the text, and so the screens' glow (their emission follows the image)
	protected void UpdateBrightness()
	{
		float brightness = R3D_MFDBrightnessAction.GetBrightness(m_Data.GetSignals(), R3D_MFDBrightnessAction.SIGNAL, R3D_CrewAccess.ControllerOf(GetOwner()));
		if (brightness == m_fBrightness)
			return;
		m_fBrightness = brightness;
		// perceptual: the glow is tone mapped, a linear dim barely shows
		float level = Math.Pow(brightness, 2.2);
		foreach (R3D_MFDScreen s : m_aScreens)
		{
			if (s.m_wDimmer)
				s.m_wDimmer.SetOpacity(1 - level);	// darkens the finished picture
			else if (s.m_wContent)
				s.m_wContent.SetOpacity(level);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateText(R3D_MFDScreen s, bool blinkOn)
	{
		if (!s.m_aPages || !s.m_aPages.IsIndexValid(s.m_iPage))
			return;
		foreach (int i, R3D_FlightText parsed : s.m_aParsed)
		{
			TextWidget t = s.m_aTextWidgets[i];
			if (!t)
				continue;
			if (parsed.m_bBlink && t.IsVisible() != blinkOn)
				t.SetVisible(blinkOn);
			// only touch the widget when the text changes, so the render target is not redrawn needlessly
			string filled = m_Data.FillParsed(parsed);
			if (t.GetText() != filled)
				t.SetText(filled);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The camera is within m_fDrawDistance of the middle of the screens (of the aircraft until they are bound)
	//! margin: metres more than that
	protected bool CameraNear(IEntity owner, float margin = 0)
	{
		vector cam[4];
		owner.GetWorld().GetCurrentCamera(cam);
		vector centre = owner.GetOrigin();
		if (m_bHasCentre)
			centre = owner.CoordToParent(m_vScreensCentre);
		return vector.DistanceSq(cam[3], centre) < (m_fDrawDistance + margin) * (m_fDrawDistance + margin);
	}
	static const float BUILD_MARGIN = 30;	// m: longer than the way from an aircraft's origin to its screens

}