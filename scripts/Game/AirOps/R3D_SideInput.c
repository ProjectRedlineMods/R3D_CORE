//! Arma Reforger. Leave native seat, chat and radio controls available at a desk.
modded class SCR_VONController
{
	protected bool m_bR3DVoicePending;

	// VONDirect starts on DOWN, even though its preset is named "hold".
	// Only share the tap window if the user's two keyboard bindings overlap.
	protected void R3D_VoiceHeld()
	{
		if (!m_bR3DVoicePending)
			return;
		m_bR3DVoicePending = false;
		if (m_InputManager && m_InputManager.GetActionTriggered(ACTION_DIRECT) && R3D_SideStationComponent.LocalActive())
			super.ActionVONProximity(1, EActionTrigger.DOWN);
	}

	override protected void ActionVONProximity(float value, EActionTrigger reason = EActionTrigger.UP)
	{
		if (m_bR3DVoicePending)
		{
			GetGame().GetCallqueue().Remove(R3D_VoiceHeld);
			m_bR3DVoicePending = false;
			if (reason == EActionTrigger.UP)
				return;
		}
		if (reason == EActionTrigger.DOWN && R3D_SideStationComponent.LocalActive() && m_InputManager && m_InputManager.IsContextActive("R3D_SideStationContext")
			&& R3D_DecoyTrigger.SharesKey(ACTION_DIRECT, "R3D_SideLock", EInputDeviceType.KEYBOARD))
		{
			m_bR3DVoicePending = true;
			GetGame().GetCallqueue().CallLater(R3D_VoiceHeld, 170, false);
			return;
		}
		super.ActionVONProximity(value, reason);
	}
}

modded class SCR_PlayerController
{
	// The native vehicle camera also binds the right mouse button, left
	// trigger and right stick click to focus. Leave the desk at normal FOV.
	override void ActionFocusToggleVehicle(float value = 0, EActionTrigger reason = 0)
	{
		if (!R3D_SideStationComponent.LocalActive())
			super.ActionFocusToggleVehicle(value, reason);
	}

	override float GetFocusValue(float adsProgress = 0, float dt = -1)
	{
		if (R3D_SideStationComponent.LocalActive())
			return 0;
		return super.GetFocusValue(adsProgress, dt);
	}
}
