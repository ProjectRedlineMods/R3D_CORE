//! One control of the open close-up: its widgets, and what the mouse or gamepad does to them
class R3D_PanelControlView : ScriptedWidgetEventHandler
{
	static const ResourceName LAYOUT = "{6A11C0A1AD000003}UI/layouts/ControlPanel/R3D_ControlPanelSwitch.layout";
	static const float CAPTION_WIDTH = 320;
	static const float CAPTION_HEIGHT = 32;
	static const float LETTER = 13;	// width of a caption letter
	static const float BLOCKED = 0.45;	// how strongly a part lights up that can't be used now

	protected R3D_ControlPanelDialog m_Dialog;
	protected ref R3D_PanelControl m_Control;
	protected Widget m_wRoot, m_wGlow, m_wPlate, m_wButton;
	protected TextWidget m_wCaption;

	//------------------------------------------------------------------------------------------------
	void R3D_PanelControlView(R3D_ControlPanelDialog dialog, R3D_PanelControl control, ResourceName lit, Widget parent, float width, float height)
	{
		m_Dialog = dialog;
		m_Control = control;
		m_wRoot = GetGame().GetWorkspace().CreateWidgets(LAYOUT, parent);
		if (!m_wRoot)
			return;
		float x = control.m_fX * width;
		float y = control.m_fY * height;
		FrameSlot.SetPos(m_wRoot, 0, 0);
		FrameSlot.SetSize(m_wRoot, width, height);

		m_wButton = m_wRoot.FindAnyWidget("Button");
		FrameSlot.SetSize(m_wButton, control.m_fWidth, control.m_fHeight);
		FrameSlot.SetPos(m_wButton, x - control.m_fWidth * 0.5, y - control.m_fHeight * 0.5);
		m_wButton.AddHandler(this);

		// a window onto the lit picture, which lies exactly over the panel picture
		m_wGlow = m_wRoot.FindAnyWidget("Glow");
		float left = x - control.m_fWidth * 0.5 - control.m_fLitMargin;
		float top = y - control.m_fHeight * 0.5 - control.m_fLitMargin;
		FrameSlot.SetPos(m_wGlow, left, top);
		FrameSlot.SetSize(m_wGlow, control.m_fWidth + control.m_fLitMargin * 2, control.m_fHeight + control.m_fLitMargin * 2);
		m_wGlow.SetFlags(WidgetFlags.CLIPCHILDREN);
		ImageWidget picture = ImageWidget.Cast(m_wRoot.FindAnyWidget("Lit"));
		FrameSlot.SetPos(picture, -left, -top);
		FrameSlot.SetSize(picture, width, height);
		picture.SetFlags(WidgetFlags.INHERIT_CLIPPING);
		if (!lit.IsEmpty() && picture.LoadImageTexture(0, lit))
			picture.SetImage(0);
		else
			picture.SetVisible(false);

		m_wCaption = TextWidget.Cast(m_wRoot.FindAnyWidget("Caption"));
		m_wCaption.SetOutline(2, 0xE0000000);
		m_wCaption.SetShadow(18, 0xFF000000);
		FrameSlot.SetSize(m_wCaption, CAPTION_WIDTH, CAPTION_HEIGHT);
		FrameSlot.SetPos(m_wCaption, x - CAPTION_WIDTH * 0.5, Math.Min(y + control.m_fHeight * 0.5 + 2, height - CAPTION_HEIGHT));
		// behind the name, over the panel's own print; the lit picture already paints that print over
		if (lit.IsEmpty())
			m_wPlate = m_wRoot.FindAnyWidget("Plate");
		m_wGlow.SetVisible(false);
		m_wCaption.SetVisible(false);
	}

	Widget GetButton()
	{
		return m_wButton;
	}

	R3D_PanelControl GetControl()
	{
		return m_Control;
	}

	//------------------------------------------------------------------------------------------------
	//! Lit with its name below while the mouse or gamepad is on it, otherwise nothing over the picture
	void Update(IEntity aircraft, bool usable, bool picked)
	{
		if (!m_wRoot)
			return;
		m_wGlow.SetVisible(picked);
		m_wCaption.SetVisible(picked);
		if (m_wPlate)
			m_wPlate.SetVisible(picked);
		if (!picked)
			return;
		float opacity = 1;
		if (!usable)
			opacity = BLOCKED;
		m_wGlow.SetOpacity(opacity);
		string name = m_Control.m_sCaption + StateText(m_Control.GetState(aircraft));
		m_wCaption.SetText(name);
		if (!m_wPlate)
			return;
		float width = name.Length() * LETTER + 16;
		FrameSlot.SetSize(m_wPlate, width, CAPTION_HEIGHT - 4);
		FrameSlot.SetPos(m_wPlate, FrameSlot.GetPosX(m_wCaption) + (CAPTION_WIDTH - width) * 0.5, FrameSlot.GetPosY(m_wCaption) + 2);
	}

	protected string StateText(int state)
	{
		if (state < 0)
			return "";
		if (m_Control.m_eState == R3D_EPanelState.GEAR)
		{
			if (state == 1)
				return ": DOWN";
			return ": UP";
		}
		if (state == 1)
			return ": ON";
		return ": OFF";
	}

	//------------------------------------------------------------------------------------------------
	override bool OnClick(Widget w, int x, int y, int button)
	{
		if (button != 0 || !m_Dialog)
			return false;
		m_Dialog.Use(this);
		return true;
	}

	override bool OnMouseEnter(Widget w, int x, int y)
	{
		if (m_Dialog)
			m_Dialog.Pick(this);
		return false;
	}

	override bool OnMouseLeave(Widget w, Widget enterW, int x, int y)
	{
		if (m_Dialog)
			m_Dialog.Unpick(this);
		return false;
	}

	override bool OnFocus(Widget w, int x, int y)
	{
		if (m_Dialog)
			m_Dialog.Pick(this);
		return false;
	}

	override bool OnFocusLost(Widget w, int x, int y)
	{
		if (m_Dialog)
			m_Dialog.Unpick(this);
		return false;
	}
}

//! The close-up of a cockpit panel (R3D_OpenPanelAction): the panel alone over the cockpit view, no window around it; a working control lights up when pointed at, and a line that says
//! what the picked control does or why it can't be used. Only the player who opened it sees it.
class R3D_ControlPanelDialog : SCR_ConfigurableDialogUi
{
	static const ResourceName PRESETS = "{6A11C0A1AD000001}Configs/R3D/R3D_ControlPanelDialogs.conf";
	static const float WIDTH = 1536;	// of the picture in the layout
	static const float HEIGHT = 768;
	static const float LEAVE = 1.5;	// m the player may move from where they opened it

	protected static R3D_ControlPanelDialog s_Open;

	protected R3D_OpenPanelAction m_Action;
	protected UserActionContext m_Context;
	protected IEntity m_Aircraft;
	protected vector m_vFrom;	// where the player was, in the aircraft
	protected ref array<ref R3D_PanelControlView> m_aViews = {};
	protected R3D_PanelControlView m_Picked;
	protected TextWidget m_wHint;
	protected ref R3D_PanelCamera m_Camera;	// null: the panel is shown as a picture
	protected float m_fSinceUpdate;

	//------------------------------------------------------------------------------------------------
	void R3D_ControlPanelDialog(R3D_OpenPanelAction action, IEntity user)
	{
		m_Action = action;
		m_Context = action.GetActiveContext();
		m_Aircraft = action.GetOwner();
		m_vFrom = m_Aircraft.CoordToLocal(user.GetOrigin());
		SCR_ConfigurableDialogUi.CreateFromPreset(PRESETS, "R3D_ControlPanel", this);
	}

	static R3D_ControlPanelDialog GetOpen()
	{
		return s_Open;
	}

	void PlaceCamera()
	{
		if (m_Camera)
			m_Camera.Place();
	}

	array<ref R3D_PanelControlView> GetViews()
	{
		return m_aViews;
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuOpen(SCR_ConfigurableDialogUiPreset preset)
	{
		super.OnMenuOpen(preset);
		s_Open = this;
		// a stick or pedal held now would stay applied: its release never arrives while the close-up has the input
		ADM_AirplaneInput input = ADM_AirplaneInput.Cast(m_Aircraft.FindComponent(ADM_AirplaneInput));
		if (input)
			input.ReleaseHeldInputs();

		Widget root = GetRootWidget();
		// the menu sizes a dialog to its content: this one fills the screen and centres the panel itself
		AlignableSlot.SetHorizontalAlign(root, LayoutHorizontalAlign.Stretch);
		AlignableSlot.SetVerticalAlign(root, LayoutVerticalAlign.Stretch);
		m_wHint = TextWidget.Cast(root.FindAnyWidget("Hint"));
		Outline(m_wHint);
		Outline(root.FindAnyWidget("ButtonsLeft"));
		Outline(root.FindAnyWidget("ButtonsCenter"));
		Outline(root.FindAnyWidget("ButtonsRight"));
		ImageWidget picture = ImageWidget.Cast(root.FindAnyWidget("Picture"));
		RenderTargetWidget live = RenderTargetWidget.Cast(root.FindAnyWidget("Live"));
		ResourceName lit = m_Action.GetLitPicture();
		if (live)
			live.SetVisible(m_Action.m_bCamera);
		if (m_Action.m_bCamera && live && m_Context)
		{
			m_Camera = new R3D_PanelCamera(m_Action, m_Context, live);
			picture.SetVisible(false);
			lit = "";	// the switches move: the cut-outs would no longer fit
		}
		else if (!picture || !picture.LoadImageTexture(0, m_Action.GetPicture()))
			Print("R3D_ControlPanelDialog: no picture for " + m_Action.GetTitle(), LogLevel.WARNING);
		else
			picture.SetImage(0);

		Trim(root.FindAnyWidget("Clip"), picture, live);
		Widget controls = root.FindAnyWidget("Controls");
		foreach (R3D_PanelControl control : m_Action.GetControls())
		{
			if (!control.FindAction(m_Aircraft))
			{
				Print(string.Format("R3D_ControlPanelDialog: %1 needs a context %2 with one action", control.m_sCaption, control.m_sContext), LogLevel.WARNING);
				continue;
			}
			m_aViews.Insert(new R3D_PanelControlView(this, control, lit, controls, WIDTH, HEIGHT));
		}
		if (!m_aViews.IsEmpty() && GetGame().GetInputManager().GetLastUsedInputDevice() == EInputDeviceType.GAMEPAD)
			GetGame().GetWorkspace().SetFocusedWidget(m_aViews[0].GetButton());
		Refresh();
	}

	//! The text stands on the cockpit view, without a background: keep it readable on bright ground
	protected void Outline(Widget w)
	{
		if (!w)
			return;
		TextWidget text = TextWidget.Cast(w);
		if (text)
		{
			text.SetOutline(3, 0xF0000000);
			text.SetShadow(18, 0xFF000000);
		}
		for (Widget child = w.GetChildren(); child; child = child.GetSibling())
			Outline(child);
	}

	//------------------------------------------------------------------------------------------------
	//! Cuts away what shows past the edges of the panel; the fields of the controls stay where they are
	protected void Trim(Widget clip, Widget picture, Widget live)
	{
		vector sides = m_Action.m_vTrimSides;
		vector ends = m_Action.m_vTrimEnds;
		if (!clip || !picture || !live || (sides == vector.Zero && ends == vector.Zero))
			return;
		float left = sides[0] * WIDTH;
		float top = ends[0] * HEIGHT;
		if (m_wHint)
			FrameSlot.SetPos(m_wHint, FrameSlot.GetPosX(m_wHint) + left, FrameSlot.GetPosY(m_wHint));
		FrameSlot.SetPos(clip, FrameSlot.GetPosX(clip) + left, FrameSlot.GetPosY(clip) + top);
		FrameSlot.SetSize(clip, WIDTH * (1 - sides[0] - sides[1]), HEIGHT * (1 - ends[0] - ends[1]));
		clip.SetFlags(WidgetFlags.CLIPCHILDREN);
		FrameSlot.SetPos(picture, -left, -top);
		FrameSlot.SetPos(live, -left, -top);
		picture.SetFlags(WidgetFlags.INHERIT_CLIPPING);
		live.SetFlags(WidgetFlags.INHERIT_CLIPPING);
	}

	//------------------------------------------------------------------------------------------------
	override void OnMenuClose()
	{
		if (s_Open == this)
			s_Open = null;
		m_Camera = null;
		super.OnMenuClose();
	}

	override void OnMenuUpdate(float tDelta)
	{
		super.OnMenuUpdate(tDelta);
		m_fSinceUpdate += tDelta;
		if (m_fSinceUpdate < 0.1)
			return;
		m_fSinceUpdate = 0;
		if (!CanStay())
		{
			Close();
			return;
		}
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Still at the panel, fit, and the aircraft whole
	protected bool CanStay()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		if (!m_Aircraft || !m_Action || !me || !m_Action.WhyNot(me).IsEmpty())
			return false;
		return vector.Distance(m_Aircraft.CoordToLocal(me.GetOrigin()), m_vFrom) < LEAVE;
	}

	//------------------------------------------------------------------------------------------------
	//! Why the player can't use this control now, "" when they can
	protected string WhyNot(BaseUserAction action, IEntity user)
	{
		if (!action || !action.CanBeShown(user))
			return "#R3D-UI_NotAvailable";
		if (action.CanBePerformed(user))
			return "";
		string why = action.GetCannotPerformReason();
		if (why.IsEmpty())
			why = "#R3D-UI_NotAvailable";
		return why;
	}

	//------------------------------------------------------------------------------------------------
	protected void Refresh()
	{
		IEntity me = SCR_PlayerController.GetLocalControlledEntity();
		string hint = "Pick a switch";
		foreach (R3D_PanelControlView view : m_aViews)
		{
			BaseUserAction action = view.GetControl().FindAction(m_Aircraft);
			string why = WhyNot(action, me);
			view.Update(m_Aircraft, why.IsEmpty(), view == m_Picked);
			if (view != m_Picked || !action)
				continue;
			hint = WidgetManager.Translate(action.GetActionName());
			if (!why.IsEmpty())
				hint = hint + " (" + WidgetManager.Translate(why) + ")";
		}
		if (m_wHint)
			m_wHint.SetText(hint);
	}

	//------------------------------------------------------------------------------------------------
	void Pick(R3D_PanelControlView view)
	{
		m_Picked = view;
		Refresh();
	}

	void Unpick(R3D_PanelControlView view)
	{
		if (m_Picked != view)
			return;
		m_Picked = null;
		Refresh();
	}

	//------------------------------------------------------------------------------------------------
	//! Throw this switch, the same way as its own prompt would: the action goes through the player's character to the server
	void Use(R3D_PanelControlView view)
	{
		m_Picked = view;
		ChimeraCharacter me = ChimeraCharacter.Cast(SCR_PlayerController.GetLocalControlledEntity());
		if (!me || !CanStay())
			return;
		BaseUserAction action = view.GetControl().FindAction(m_Aircraft);
		if (action && m_Context)
			action.SetActiveContext(m_Context);	// where its sound comes from
		if (WhyNot(action, me).IsEmpty())
		{
			SCR_UISoundEntity.SoundEvent(SCR_SoundEvent.CLICK);
			me.DoStartObjectAction(action);
			me.DoPerformObjectAction(action);
		}
		Refresh();
	}
}
