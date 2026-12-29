//! While the mouse wheel trims the airplane it doesn't also scroll through the prompts or turn a knob
modded class SCR_InteractionHandlerComponent
{
	override void ActionScroll(float value, EActionTrigger reason)
	{
		if (!ADM_AirplaneInput.IsWheelTrimming())
			super.ActionScroll(value, reason);
	}
}

modded class SCR_AdjustSignalAction
{
	override protected void HandleAction(float value)
	{
		if (!m_bManualAdjustment || !ADM_AirplaneInput.IsWheelTrimming())
			super.HandleAction(value);
	}
}
