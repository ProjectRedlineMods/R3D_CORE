//! Cockpit trim control: each use moves the trim of one axis by a step (one action per direction). The prompt shows the trim
//! after the name. For players without a joystick; the trim keys and joystick switches keep working beside it.
class R3D_TrimStepAction : ScriptedUserAction
{
	[Attribute("1", UIWidgets.ComboBox, "Elevator, Aileron or Rudder", "", ParamEnumArray.FromEnum(ADM_InputType))]
	protected ADM_InputType m_eAxis;

	[Attribute("0.05", UIWidgets.EditBox, "Step per use, as a share of the surface's larger limit: positive nose up, right wing down or nose right; negative goes the other way")]
	protected float m_fStep;

	protected ADM_AirplaneInput m_Input;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Input && R3D_CrewAccess.TakeAction(pOwnerEntity))
			m_Input.StepTrim(m_eAxis, m_fStep * Sign());
	}

	//! Pitch counts like the stick inside the aircraft, forward (nose down) positive; on a panel nose up is positive
	protected float Sign()
	{
		if (m_eAxis == ADM_InputType.Elevator)
			return -1;
		return 1;
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_Input || !GetUIInfo())
			return false;
		outName = string.Format("%1 (%2%%)", WidgetManager.Translate(GetUIInfo().GetName()), Math.Round(m_Input.GetTrim(m_eAxis) * Sign() * 100));
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		if (why.IsEmpty() && !m_Input)
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
