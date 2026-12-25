//! One control of the open close-up: its widgets, and what the mouse or gamepad does to them
class R3D_PanelControlView : ScriptedWidgetEventHandler
{
	static const ResourceName LAYOUT = "{6A11C0A1AD000003}UI/layouts/ControlPanel/R3D_ControlPanelSwitch.layout";
	static const int ON = 0xFF5CE08A;
	static const int OFF = 0xFFB9C2C6;
	static const int BLOCKED = 0xFF6C7276;
	static const float LETTER = 11;	// width of a caption letter
	static const int CAPTION_HEIGHT = 26;

	protected R3D_ControlPanelDialog m_Dialog;
	protected ref R3D_PanelControl m_Control;
	protected Widget m_wRoot, m_wFace, m_wButton;
	protected TextWidget m_wCaption;
	protected ref array<Widget> m_aEdges = {};

	//------------------------------------------------------------------------------------------------
	void R3D_PanelControlView(R3D_ControlPanelDialog dialog, R3D_PanelControl control, Widget parent, float width, float height)
	{
		m_Dialog = dialog;
		m_Control = control;
		m_wRoot = GetGame().GetWorkspace().CreateWidgets(LAYOUT, parent);
		if (!m_wRoot)
			return;
		float plateWidth = control.m_sCaption.Length() * LETTER + 14;
		float w = Math.Max(control.m_fWidth, plateWidth);
		FrameSlot.SetSize(m_wRoot, w, control.m_fHeight + CAPTION_HEIGHT + 4);
		FrameSlot.SetPos(m_wRoot, control.m_fX * width - w * 0.5, control.m_fY * height - control.m_fHeight * 0.5);
		Widget field = m_wRoot.FindAnyWidget("Field");
		FrameSlot.SetSize(field, control.m_fWidth, control.m_fHeight);
		FrameSlot.SetPos(field, (w - control.m_fWidth) * 0.5, 0);
		m_wFace = m_wRoot.FindAnyWidget("Face");
		foreach (string edge : {"EdgeL", "EdgeR", "EdgeT", "EdgeB"})
			m_aEdges.Insert(m_wRoot.FindAnyWidget(edge));
		Widget plate = m_wRoot.FindAnyWidget("Plate");
		m_wCaption = TextWidget.Cast(m_wRoot.FindAnyWidget("Caption"));
		m_wCaption.SetText(control.m_sCaption);
		FrameSlot.SetSize(plate, plateWidth, CAPTION_HEIGHT);
		FrameSlot.SetPos(plate, (w - plateWidth) * 0.5, control.m_fHeight + 4);
		plate.SetVisible(!control.m_sCaption.IsEmpty());
		m_wButton = m_wRoot.FindAnyWidget("Button");
		m_wButton.AddHandler(this);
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
	void Update(IEntity aircraft, bool usable, bool picked)
	{
		if (!m_wRoot)
			return;
		int colour = OFF;
		if (m_Control.GetState(aircraft) == 1)
			colour = ON;
		else if (!usable)
			colour = BLOCKED;
		foreach (Widget edge : m_aEdges)
			edge.SetColor(Color.FromInt(colour));
		m_wCaption.SetColor(Color.FromInt(colour));
		float opacity = 0.06;
		if (picked)
			opacity = 0.32;
		m_wFace.SetOpacity(opacity);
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

//! The close-up of a cockpit panel (R3D_OpenPanelAction): the picture, a field on every working control, and a line that says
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
		TextWidget title = TextWidget.Cast(root.FindAnyWidget("PanelTitle"));
		if (title)
			title.SetText(m_Action.GetTitle());
		m_wHint = TextWidget.Cast(root.FindAnyWidget("Hint"));
		ImageWidget picture = ImageWidget.Cast(root.FindAnyWidget("Picture"));
		if (!picture || !picture.LoadImageTexture(0, m_Action.GetPicture()))
			Print("R3D_ControlPanelDialog: no picture for " + m_Action.GetTitle(), LogLevel.WARNING);
		else
			picture.SetImage(0);

		Widget controls = root.FindAnyWidget("Controls");
		foreach (R3D_PanelControl control : m_Action.GetControls())
		{
			if (!control.FindAction(m_Aircraft))
			{
				Print(string.Format("R3D_ControlPanelDialog: %1 needs a context %2 with one action", control.m_sCaption, control.m_sContext), LogLevel.WARNING);
				continue;
			}
			m_aViews.Insert(new R3D_PanelControlView(this, control, controls, WIDTH, HEIGHT));
		}
		if (!m_aViews.IsEmpty() && GetGame().GetInputManager().GetLastUsedInputDevice() == EInputDeviceType.GAMEPAD)
			GetGame().GetWorkspace().SetFocusedWidget(m_aViews[0].GetButton());
		Refresh();
	}

	override void OnMenuClose()
	{
		if (s_Open == this)
			s_Open = null;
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
