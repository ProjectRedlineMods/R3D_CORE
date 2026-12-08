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
	Widget m_wRoot;
	Widget m_wContent;
	Widget m_wDimmer;
	RTTextureWidget m_wRT;
	IEntity m_Screen;
	ref array<TextWidget> m_aTextWidgets = {};	// of the current page, in line order
	ref array<TextWidget> m_aAllText = {};		// every text widget of the layout (cleared on page change)
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Live cockpit MFD screens: UI layouts drawn onto screen parts, with text updated from the flight data")]
class R3D_MFDComponentClass : ScriptComponentClass
{
}

//! Draws a UI layout onto each MFD screen part of the aircraft (screen material BCRMap "$rendertarget") and keeps its
//! text current from the aircraft's flight data, engines and signals. Visual only: nothing runs on a dedicated server.
//! Screens draw while the aircraft has electrical power (signal AircraftIsPowerOn) and the camera is within
//! m_fDrawDistance (RTTextureWidget.SetRenderTarget / RemoveRenderTarget); with power off they show black.
class R3D_MFDComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Object, "Screens")]
	protected ref array<ref R3D_MFDScreen> m_aScreens;

	[Attribute("8", UIWidgets.Slider, "Text updates per second", "1 30 1")]
	protected float m_fUpdateRate;

	[Attribute("25", UIWidgets.Slider, "Screens draw only while the camera is this close to the aircraft (m)", "1 200 1")]
	protected float m_fDrawDistance;

	[Attribute("0", UIWidgets.CheckBox, "Draw without electrical power (for testing)")]
	protected bool m_bIgnorePower;

	protected SignalsManagerComponent m_Signals;
	protected ADM_AirplaneControllerComponent m_Controller;
	protected ref array<ADM_EngineComponent> m_aEngines = {};
	protected int m_iPowerSignal = -1;
	protected float m_fNextUpdate;
	protected float m_fTime;
	protected bool m_bBound;
	protected bool m_bDrawing;
	protected bool m_bAttached;	// render targets attached for the current m_bDrawing
	protected bool m_bPowered;
	protected float m_fBrightness = -1;	// last applied "MFDBrightness" (R3D_MFDBrightnessAction)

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
		m_fNextUpdate = 0;
	}

	//! Shows the next page of screen `screen`, wrapping round
	void NextPage(int screen)
	{
		if (!m_aScreens.IsIndexValid(screen) || !m_aScreens[screen].m_aPages || m_aScreens[screen].m_aPages.IsEmpty())
			return;
		SetPage(screen, (m_aScreens[screen].m_iPage + 1) % m_aScreens[screen].m_aPages.Count());
	}

	//! One line describing the component and each screen (for tests and debugging)
	string DebugState()
	{
		vector cam[4];
		GetOwner().GetWorld().GetCurrentCamera(cam);
		string s = string.Format("bound %1, drawing %2, power %3, camera %4 m away, screens:", m_bBound, m_bDrawing, HasPower(), vector.Distance(cam[3], GetOwner().GetOrigin()));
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
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		array<Managed> engines = {};
		owner.FindComponents(ADM_EngineComponent, engines);
		m_aEngines.Resize(engines.Count());
		foreach (Managed m : engines)
		{
			ADM_EngineComponent e = ADM_EngineComponent.Cast(m);
			int i = e.GetIndex() - 1;
			if (m_aEngines.IsIndexValid(i))
				m_aEngines[i] = e;
		}

		SlotManagerComponent slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
		bool all = true;
		foreach (R3D_MFDScreen s : m_aScreens)
		{
			if (s.m_wRT)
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
				continue;
			}
			s.m_wRT = RTTextureWidget.Cast(s.m_wRoot.FindAnyWidget(s.m_sRTWidget));
			if (!s.m_wRT)
			{
				Print("R3D_MFDComponent: no RTTextureWidget " + s.m_sRTWidget + " in " + s.m_sLayout, LogLevel.WARNING);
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
		s.m_aTextWidgets.Clear();
		if (!s.m_aPages || !s.m_aPages.IsIndexValid(s.m_iPage))
			return;
		// page only widgets: hide every other page's, show this one's
		foreach (int p, R3D_MFDPage other : s.m_aPages)
			ShowWidgets(s.m_wRoot, other.m_sShow, false);
		R3D_MFDPage page = s.m_aPages[s.m_iPage];
		ShowWidgets(s.m_wRoot, page.m_sShow, true);

		foreach (R3D_MFDLine line : page.m_aLines)
			s.m_aTextWidgets.Insert(TextWidget.Cast(s.m_wRoot.FindAnyWidget(line.m_sWidget)));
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
			float v = FieldValue(owner, g.m_sField, ok);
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
		m_fTime += timeSlice;
		if (!m_bBound)
			Setup(owner);

		bool draw = CameraNear(owner);
		// bind once when the camera comes near, unbind once when it leaves: rebinding every frame restarts the
		// render target and the text flickers in and out
		if (draw != m_bDrawing || !m_bAttached)
		{
			if (draw != m_bDrawing)
				m_fNextUpdate = 0;
			m_bDrawing = draw;
			foreach (R3D_MFDScreen s : m_aScreens)
			{
				if (!s.m_wRT || !s.m_Screen)
					continue;
				// draw the layout onto the screen part's "$rendertarget" material only while someone can see it
				if (draw)
					s.m_wRT.SetRenderTarget(s.m_Screen);
				else
					s.m_wRT.RemoveRenderTarget(s.m_Screen);
			}
			m_bAttached = true;
		}
		if (!m_bDrawing)
			return;
		// gauges move every frame (smooth needles and horizon), text at the update rate
		if (m_bPowered)
		{
			foreach (R3D_MFDScreen gs : m_aScreens)
			{
				if (gs.m_wRoot && gs.m_aPages && gs.m_aPages.IsIndexValid(gs.m_iPage))
					UpdateGauges(owner, gs);
			}
		}
		if (m_fTime < m_fNextUpdate)
			return;
		m_fNextUpdate = m_fTime + 1 / Math.Max(m_fUpdateRate, 1);

		bool powered = m_bIgnorePower || HasPower();
		m_bPowered = powered;
		bool blinkOn = Math.Mod(m_fTime, 1.0) < 0.6;
		// the panel lighting control dims the text, and so the screens' glow (their emission follows the image)
		float brightness = R3D_MFDBrightnessAction.GetBrightness(m_Signals);
		bool newBrightness = brightness != m_fBrightness;
		m_fBrightness = brightness;
		foreach (R3D_MFDScreen s : m_aScreens)
		{
			if (!s.m_wRoot)
				continue;
			if (s.m_wContent && s.m_wContent.IsVisible() != powered)
				s.m_wContent.SetVisible(powered);
			if (newBrightness)
			{
				// perceptual: the glow is tone mapped, a linear dim barely shows
				float level = Math.Pow(brightness, 2.2);
				if (s.m_wDimmer)
					s.m_wDimmer.SetOpacity(1 - level);	// darkens the finished picture
				else if (s.m_wContent)
					s.m_wContent.SetOpacity(level);
			}
			if (!powered || !s.m_aPages || !s.m_aPages.IsIndexValid(s.m_iPage))
				continue;
			foreach (int i, R3D_MFDLine line : s.m_aPages[s.m_iPage].m_aLines)
			{
				TextWidget t = s.m_aTextWidgets[i];
				if (!t)
					continue;
				string text = line.m_sText;
				if (text.StartsWith("!"))
				{
					text = text.Substring(1, text.Length() - 1);
					if (t.IsVisible() != blinkOn)
						t.SetVisible(blinkOn);
				}
				// only touch the widget when the text changes, so the render target is not redrawn needlessly
				string filled = Fill(owner, text);
				if (t.GetText() != filled)
					t.SetText(filled);
			}
		}
	}

	protected bool CameraNear(IEntity owner)
	{
		vector cam[4];
		owner.GetWorld().GetCurrentCamera(cam);
		return vector.DistanceSq(cam[3], owner.GetOrigin()) < m_fDrawDistance * m_fDrawDistance;
	}

	protected bool HasPower()
	{
		if (!m_Signals)
			return false;
		if (m_iPowerSignal == -1)
			m_iPowerSignal = m_Signals.FindSignal("AircraftIsPowerOn");
		if (m_iPowerSignal == -1)
			return false;
		return m_Signals.GetSignalValue(m_iPowerSignal) > 0.5;
	}

	//------------------------------------------------------------------------------------------------
	//! The text with every {FIELD} or {FIELD:decimals} replaced by its live value
	protected string Fill(IEntity owner, string text)
	{
		int open = text.IndexOf("{");
		if (open == -1)
			return text;
		string result;
		while (open != -1)
		{
			int close = text.IndexOfFrom(open, "}");
			if (close == -1)
				break;
			result += text.Substring(0, open);
			string field = text.Substring(open + 1, close - open - 1);
			int decimals = -1;
			int colon = field.IndexOf(":");
			if (colon != -1)
			{
				decimals = field.Substring(colon + 1, field.Length() - colon - 1).ToInt();
				field = field.Substring(0, colon);
			}
			result += Field(owner, field, decimals);
			text = text.Substring(close + 1, text.Length() - close - 1);
			open = text.IndexOf("{");
		}
		return result + text;
	}

	protected string Num(float v, int decimals, int defDecimals)
	{
		if (decimals < 0)
			decimals = defDecimals;
		if (decimals == 0)
		{
			int r = Math.Round(v);	// through int, so a small negative shows "0", not "-0"
			return r.ToString();
		}
		return v.ToString(-1, decimals);
	}

	protected string Pad(int v, int width)
	{
		string s = Math.AbsInt(v).ToString();
		while (s.Length() < width)
			s = "0" + s;
		if (v < 0)
			s = "-" + s;
		return s;
	}

	protected string Field(IEntity owner, string f, int decimals)
	{
		// tape label: value rounded down to a step plus an offset, {IAS@10+20}
		int at = f.IndexOf("@");
		if (at != -1)
		{
			string spec = f.Substring(at + 1, f.Length() - at - 1);
			f = f.Substring(0, at);
			float add;
			int sign = spec.IndexOf("+");
			if (sign == -1)
				sign = spec.IndexOf("-");
			if (sign != -1)
			{
				add = spec.Substring(sign, spec.Length() - sign).ToFloat();
				spec = spec.Substring(0, sign);
			}
			float step = Math.Max(spec.ToFloat(), 0.001);
			bool okTape;
			float tv = FieldValue(owner, f, okTape);
			if (!okTape)
				return "?" + f;
			float label = Math.Floor(tv / step) * step + add;
			if (label < 0 && (f == "IAS" || f == "GS" || f == "RALT"))
				return "";
			if (f == "HDG")
				label = Math.Mod(Math.Mod(label, 360) + 360, 360);
			return Num(label, decimals, 0);
		}

		if (f == "TIME")
		{
			ChimeraWorld world = ChimeraWorld.CastFrom(owner.GetWorld());
			if (!world || !world.GetTimeAndWeatherManager())
				return "--:--:--";
			TimeContainer tc = world.GetTimeAndWeatherManager().GetTime();
			return Pad(tc.m_iHours, 2) + ":" + Pad(tc.m_iMinutes, 2) + ":" + Pad(tc.m_iSeconds, 2);
		}
		if (f == "HDG")
		{
			bool okHdg;
			int hdg = Math.Round(FieldValue(owner, f, okHdg));
			return Pad(hdg % 360, 3);
		}
		if (f == "GEAR")
		{
			if (m_Controller && !m_Controller.IsGearDeployed())
				return "UP";
			return "DOWN";
		}
		if (f == "PWR")
			return OnOff(m_Controller && m_Controller.GetPowerStatus());
		if (f == "APU")
			return OnOff(m_Controller && m_Controller.GetAPUStatus());
		if (f.StartsWith("ENG") && f.Length() > 3)
		{
			int ei = f.Substring(3, f.Length() - 3).ToInt() - 1;
			if (!m_aEngines.IsIndexValid(ei) || !m_aEngines[ei])
				return "--";
			if (m_aEngines[ei].GetEngineStatus())
				return "RUN";
			return "OFF";
		}

		bool ok;
		float v = FieldValue(owner, f, ok);
		if (!ok)
		{
			int kindUnused;
			if (EngineIndex(f, kindUnused) != -2)
				return "--";	// engine field of a missing engine
			return "?" + f;
		}
		int def = 0;
		if (f == "PITCH" || f == "ROLL" || f.StartsWith("BLADE"))
			def = 1;
		return Num(v, decimals, def);
	}

	//! Engine index (0-based) of a per engine field such as RPM2, -1 if that engine is missing, -2 if not an engine field
	protected int EngineIndex(string f, out int kind)
	{
		string names[4] = {"RPM", "NP", "BLADE", "LOAD"};
		for (int k = 0; k < 4; k++)
		{
			string n = names[k];
			if (!f.StartsWith(n) || f.Length() == n.Length())
				continue;
			kind = k;
			int idx = f.Substring(n.Length(), f.Length() - n.Length()).ToInt() - 1;
			if (!m_aEngines.IsIndexValid(idx) || !m_aEngines[idx])
				return -1;
			return idx;
		}
		return -2;
	}

	//------------------------------------------------------------------------------------------------
	//! Numeric value of a field (see R3D_MFDLine); ok false for unknown or text only fields
	float FieldValue(IEntity owner, string f, out bool ok)
	{
		ok = true;
		Physics ph = owner.GetPhysics();
		vector vel;
		if (ph)
			vel = ph.GetVelocity();

		if (f == "IAS" || f == "GS")
			return vel.Length() * 1.943844;
		if (f == "ALT")
			return owner.GetOrigin()[1] * 3.28084;
		if (f == "RALT")
		{
			vector o = owner.GetOrigin();
			return (o[1] - owner.GetWorld().GetSurfaceY(o[0], o[2])) * 3.28084;
		}
		if (f == "VS")
			return vel[1] * 196.8504;
		if (f == "HDG")
		{
			float hdg = owner.GetYawPitchRoll()[0];
			return Math.Mod(Math.Mod(hdg, 360) + 360, 360);
		}
		if (f == "PITCH")
			return owner.GetYawPitchRoll()[1];
		if (f == "ROLL")
			return owner.GetYawPitchRoll()[2];
		if (f == "FLAPS")
			return SignalValue("FlapDeflection");
		if (f.StartsWith("SIG_"))
			return SignalValue(f.Substring(4, f.Length() - 4));

		int kind;
		int idx = EngineIndex(f, kind);
		if (idx >= 0)
		{
			ADM_EngineComponent e = m_aEngines[idx];
			switch (kind)
			{
				case 0: return 100 * e.GetRPM() / Math.Max(e.GetMaxRPM(), 1);
				case 1: return e.GetRPM();
				case 2: return e.GetPitch();
				case 3: return 100 * e.GetPropLoad();
			}
		}
		ok = false;
		return 0;
	}

	protected string OnOff(bool on)
	{
		if (on)
			return "ON";
		return "OFF";
	}

	protected float SignalValue(string name)
	{
		if (!m_Signals)
			return 0;
		int i = m_Signals.FindSignal(name);
		if (i == -1)
			return 0;
		return m_Signals.GetSignalValue(i);
	}
}
