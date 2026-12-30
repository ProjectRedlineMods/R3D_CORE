//! Arma Reforger: a key beside a cockpit screen that shows its next page, or one page. The page is replicated, so both
//! pilots and players who join later see the same.
class R3D_MFDPageAction : ScriptedUserAction
{
	[Attribute("", UIWidgets.EditBox, "Slot of the screen (R3D_MFDScreen m_sSlot)")]
	protected string m_sSlot;

	[Attribute("-1", UIWidgets.EditBox, "Page to show, from 0; -1: the next one, -2: the one before")]
	protected int m_iPage;

	protected R3D_MFDComponent m_MFD;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_MFD = R3D_MFDComponent.Cast(pOwnerEntity.FindComponent(R3D_MFDComponent));
	}

	protected int GetTarget()
	{
		if (!m_MFD)
			return -1;
		int count = m_MFD.GetPageCount(m_sSlot);
		if (count < 2 || m_iPage >= count)
			return -1;
		if (m_iPage >= 0)
			return m_iPage;
		if (m_iPage == -2)
			return (m_MFD.GetSetPage(m_sSlot) + count - 1) % count;
		return (m_MFD.GetSetPage(m_sSlot) + 1) % count;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(pOwnerEntity);
		int page = GetTarget();
		if (controller && page >= 0 && controller.TakeAction())
			controller.Rpc_Server_SetSignalValue(R3D_MFDComponent.PageSignal(m_sSlot), m_MFD.NextPageChoice(m_sSlot, page));
	}

	override bool GetActionNameScript(out string outName)
	{
		int page = GetTarget();
		if (page < 0)
			return false;
		outName = "Show " + m_MFD.GetPageName(m_sSlot, page);
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.CREW);
		if (why.IsEmpty() && GetTarget() < 0)
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}

//! Longer or shorter range on the page a cockpit screen shows (R3D_MFDPage, Ranges). Hidden while that page has none
class R3D_MFDRangeAction : ScriptedUserAction
{
	[Attribute("", UIWidgets.EditBox, "Slot of the screen (R3D_MFDScreen m_sSlot)")]
	protected string m_sSlot;

	[Attribute("1", UIWidgets.EditBox, "1: the next longer range, -1: the next shorter one")]
	protected int m_iStep;

	protected R3D_MFDComponent m_MFD;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_MFD = R3D_MFDComponent.Cast(pOwnerEntity.FindComponent(R3D_MFDComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(pOwnerEntity);
		if (!m_MFD || !controller)
			return;
		int range = m_MFD.GetRangeIndex(m_sSlot, m_iStep);
		if (range >= 0 && controller.TakeAction())
			controller.Rpc_Server_SetSignalValue(m_MFD.RangeSignal(m_sSlot), range);
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_MFD && m_MFD.GetRangeIndex(m_sSlot) >= 0;
	}

	//! The game asks this again on the server before it performs the action
	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.CREW);
		if (why.IsEmpty() && (!m_MFD || m_MFD.GetRangeIndex(m_sSlot, m_iStep) < 0))
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
