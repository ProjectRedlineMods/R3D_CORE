//! Where a control panel close-up reads whether a control is on
enum R3D_EPanelState
{
	NONE,		//!< no on/off (e.g. a dial)
	POWER,		//!< electrical power
	APU,		//!< the APU runs
	ENGINE,		//!< the engine m_iEngine runs
	GEAR,		//!< the landing gear is selected down
	SIGNAL,		//!< the vehicle signal m_sSignal is above one half
	LIGHT		//!< the vehicle light m_eLight is on
}

//! The position of a cockpit switch, read from what it controls: the same on every machine
[BaseContainerProps()]
class R3D_SwitchState
{
	[Attribute("0", UIWidgets.ComboBox, "What tells whether it is on", enums: ParamEnumArray.FromEnum(R3D_EPanelState))]
	R3D_EPanelState m_eState;

	[Attribute("1", UIWidgets.EditBox, "ENGINE: number of the engine")]
	int m_iEngine;

	[Attribute("", UIWidgets.EditBox, "SIGNAL: name of the vehicle signal")]
	string m_sSignal;

	[Attribute("0", UIWidgets.CheckBox, "SIGNAL: on while the signal is off, e.g. a display that a signal stows")]
	bool m_bInvert;

	[Attribute("0", UIWidgets.ComboBox, "LIGHT: type of the vehicle light", enums: ParamEnumArray.FromEnum(ELightType))]
	ELightType m_eLight;

	//------------------------------------------------------------------------------------------------
	//! 1 on, 0 off, -1 when it has no on and off
	int GetState(IEntity aircraft)
	{
		if (!aircraft || m_eState == R3D_EPanelState.NONE)
			return -1;
		if (m_eState == R3D_EPanelState.SIGNAL)
			return R3D_SignalToggleAction.IsOn(R3D_CrewAccess.ControllerOf(aircraft), SignalsManagerComponent.Cast(aircraft.FindComponent(SignalsManagerComponent)), m_sSignal) != m_bInvert;
		if (m_eState == R3D_EPanelState.LIGHT)
		{
			BaseLightManagerComponent lights = BaseLightManagerComponent.Cast(aircraft.FindComponent(BaseLightManagerComponent));
			return lights && lights.GetLightsState(m_eLight);
		}
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(aircraft);
		if (!controller)
			return -1;
		switch (m_eState)
		{
			case R3D_EPanelState.POWER:
				return controller.GetPowerStatus();
			case R3D_EPanelState.APU:
				return controller.GetAPUStatus();
			case R3D_EPanelState.GEAR:
				return controller.IsGearDeployed();
			case R3D_EPanelState.ENGINE:
				foreach (ADM_EngineComponent engine : controller.GetEngines())
				{
					if (engine.GetIndex() == m_iEngine)
						return engine.GetEngineStatus();
				}
		}
		return -1;
	}
}

//! One switch or dial on a control panel close-up. It uses an action the aircraft already has, so who may use it, what it
//! does and what the server checks stay in that action.
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sCaption")]
class R3D_PanelControl : R3D_SwitchState
{
	[Attribute("", UIWidgets.EditBox, "Short name, shown under the part while it is pointed at")]
	string m_sCaption;

	[Attribute("0.5", UIWidgets.EditBox, "Middle of the control in the picture, 0 (left) to 1 (right)")]
	float m_fX;

	[Attribute("0.5", UIWidgets.EditBox, "Middle of the control in the picture, 0 (top) to 1 (bottom)")]
	float m_fY;

	[Attribute("60", UIWidgets.EditBox, "Width of the clickable field (the picture is 1536 wide)")]
	float m_fWidth;

	[Attribute("60", UIWidgets.EditBox, "Height of the clickable field (the picture is 768 high)")]
	float m_fHeight;

	[Attribute("10", UIWidgets.EditBox, "How far around the clickable field the lit picture shows, for a part larger than its field")]
	float m_fLitMargin;

	[Attribute("", UIWidgets.EditBox, "Context of the aircraft's ActionsManagerComponent that holds the action, and only that one: the game does not keep the actions of a context in the order of the prefab")]
	string m_sContext;

	//------------------------------------------------------------------------------------------------
	//! The action behind this control, null when the aircraft has none or the context holds several
	BaseUserAction FindAction(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		ActionsManagerComponent manager = ActionsManagerComponent.Cast(aircraft.FindComponent(ActionsManagerComponent));
		if (!manager)
			return null;
		UserActionContext context = manager.GetContext(m_sContext);
		if (!context || context.GetActionsCount() != 1)
			return null;
		return context.GetAction(0);
	}
}

//! One interaction for a whole cockpit panel: opens a straight-on close-up picture of it, with every working switch and dial
//! to click. Put it in a context on the panel. The contexts of the single switches stay in the aircraft, out of reach
//! (e.g. Offset 0 -50 0), so that they no longer show as prompts of their own. See docs/CONTROL_PANELS.md.
class R3D_OpenPanelAction : ScriptedUserAction
{
	[Attribute("Control panel", UIWidgets.EditBox, "Name of the panel, shown in the prompt")]
	protected string m_sTitle;

	[Attribute("", UIWidgets.ResourceNamePicker, "Straight-on picture of the panel, twice as wide as high", "edds")]
	protected ResourceName m_sPicture;

	[Attribute("", UIWidgets.ResourceNamePicker, "The same picture with only the working parts, brightened, and the rest transparent: what lights up under the mouse", "edds")]
	protected ResourceName m_sLitPicture;

	[Attribute("0", UIWidgets.CheckBox, "Show the real panel through a camera instead of the pictures", category: "Camera")]
	bool m_bCamera;

	[Attribute("0 0 -0.45", UIWidgets.EditBox, "Camera place, from this action's context, in the aircraft's axes (right, up, forward), m", category: "Camera")]
	vector m_vCameraOffset;

	[Attribute("0 0 1", UIWidgets.EditBox, "Camera direction in the aircraft's axes: square to the panel", category: "Camera")]
	vector m_vCameraDirection;

	[Attribute("0 1 0", UIWidgets.EditBox, "Up in the close-up, in the aircraft's axes", category: "Camera")]
	vector m_vCameraUp;

	[Attribute("24", UIWidgets.EditBox, "Vertical field of view, degrees", category: "Camera")]
	float m_fCameraFOV;

	[Attribute("0.03", UIWidgets.EditBox, "Nothing closer to the camera than this is drawn, m. Set it past parts that move in front of the panel, such as throttle levers", category: "Camera")]
	float m_fCameraNear;
	[Attribute("1", UIWidgets.EditBox, "Exposure of the close-up against the player's view: below 1 for a panel in the sun, such as a side console", category: "Camera")]
	float m_fCameraExposure;

	[Attribute("0 0 0", UIWidgets.EditBox, "Cut off at the left and right edge, 0 to 1 of the width, so that only the panel shows")]
	vector m_vTrimSides;

	[Attribute("0 0 0", UIWidgets.EditBox, "Cut off at the top and bottom edge, 0 to 1 of the height")]
	vector m_vTrimEnds;

	[Attribute("", UIWidgets.Object, "The working switches and dials")]
	protected ref array<ref R3D_PanelControl> m_aControls;

	string GetTitle()
	{
		return m_sTitle;
	}

	ResourceName GetPicture()
	{
		return m_sPicture;
	}

	ResourceName GetLitPicture()
	{
		return m_sLitPicture;
	}

	array<ref R3D_PanelControl> GetControls()
	{
		return m_aControls;
	}

	//------------------------------------------------------------------------------------------------
	//! Why this user can't have the close-up open now, "" when they can
	string WhyNot(IEntity user)
	{
		IEntity aircraft = GetOwner();
		if (!aircraft)
			return "#R3D-UI_NotAvailable";
		DamageManagerComponent damage = DamageManagerComponent.Cast(aircraft.GetRootParent().FindComponent(DamageManagerComponent));
		if (damage && damage.IsDestroyed())
			return "#R3D-UI_NotAvailable";
		return R3D_CrewAccess.WhyNot(aircraft, user, R3D_ECrewRole.ABOARD);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		return m_aControls && !m_aControls.IsEmpty() && WhyNot(user).IsEmpty();
	}

	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	override bool CanBroadcastScript()
	{
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (pUserEntity == SCR_PlayerController.GetLocalControlledEntity() && !R3D_ControlPanelDialog.GetOpen())
			new R3D_ControlPanelDialog(this, pUserEntity);
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = m_sTitle;
		return true;
	}
}
