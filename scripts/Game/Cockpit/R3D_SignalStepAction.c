//! Arma Reforger: a cockpit knob with named positions. Each use turns it one position on; the position is the value of a
//! vehicle signal (0, 1, 2 ...), set on the server and replicated by the airplane controller.
class R3D_SignalStepAction : ScriptedUserAction
{
	[Attribute("", UIWidgets.EditBox, "Vehicle signal that holds the position")]
	protected string m_sSignal;

	[Attribute("", UIWidgets.EditBox, "Names of the positions from 0, comma separated")]
	protected string m_sPositions;

	[Attribute("0", UIWidgets.EditBox, "Position until the crew has used the knob")]
	protected int m_iDefault;

	[Attribute("1", UIWidgets.EditBox, "Positions per use; negative turns the other way")]
	protected int m_iStep;

	[Attribute("1", UIWidgets.CheckBox, "Goes on from the last position to the first")]
	protected bool m_bWrap;

	[Attribute("2", UIWidgets.ComboBox, "Who may use it", enums: ParamEnumArray.FromEnum(R3D_ECrewRole))]
	protected R3D_ECrewRole m_eWho;

	protected ref array<string> m_aNames = {};

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_sPositions.Split(",", m_aNames, true);
	}

	int GetPosition()
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(GetOwner());
		if (!controller)
			return m_iDefault;
		return Math.Round(controller.GetSetSignal(m_sSignal, m_iDefault));
	}

	protected int GetNext()
	{
		int next = GetPosition() + m_iStep;
		int last = m_aNames.Count() - 1;
		if (m_bWrap && last >= 0)
			return ((next % (last + 1)) + last + 1) % (last + 1);
		return Math.Max(Math.Min(next, last), 0);
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(pOwnerEntity);
		if (controller && !m_aNames.IsEmpty() && controller.TakeAction())
			controller.Rpc_Server_SetSignalValue(m_sSignal, GetNext());
	}

	override bool GetActionNameScript(out string outName)
	{
		int at = GetPosition();
		if (!GetUIInfo() || !m_aNames.IsIndexValid(at))
			return false;
		outName = string.Format("%1 (%2)", WidgetManager.Translate(GetUIInfo().GetName()), m_aNames[at]);
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, m_eWho);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
