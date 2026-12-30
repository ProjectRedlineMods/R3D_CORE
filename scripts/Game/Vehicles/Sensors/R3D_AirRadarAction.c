enum R3D_EAirRadarControl
{
	POWER,			//!< on or off
	RANGE_UP,		//!< longer range on the screen
	RANGE_DOWN,
	NEXT_TARGET,	//!< track the next contact
	DROP_TARGET		//!< stop tracking
}

//! A switch of the aircraft's radar (R3D_AirRadarComponent), for its crew
class R3D_AirRadarAction : ScriptedUserAction
{
	[Attribute("0", UIWidgets.ComboBox, "What it does", enums: ParamEnumArray.FromEnum(R3D_EAirRadarControl))]
	protected R3D_EAirRadarControl m_eControl;

	[Attribute("", UIWidgets.EditBox, "Only while a page is up: slot of its screen (R3D_MFDScreen); empty for always")]
	protected string m_sSlot;

	[Attribute("RADAR", UIWidgets.EditBox, "Name of that page (R3D_MFDPage)")]
	protected string m_sPage;

	protected R3D_AirRadarComponent m_Radar;
	protected R3D_MFDComponent m_MFD;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Radar = R3D_AirRadarComponent.Of(pOwnerEntity);
		m_MFD = R3D_MFDComponent.Cast(pOwnerEntity.FindComponent(R3D_MFDComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Radar || !R3D_CrewAccess.TakeAction(pOwnerEntity))
			return;
		switch (m_eControl)
		{
			case R3D_EAirRadarControl.POWER: m_Radar.SetOn(!m_Radar.IsOn()); break;
			case R3D_EAirRadarControl.RANGE_UP: m_Radar.StepScale(1); break;
			case R3D_EAirRadarControl.RANGE_DOWN: m_Radar.StepScale(-1); break;
			case R3D_EAirRadarControl.NEXT_TARGET: m_Radar.ChooseNext(); break;
			case R3D_EAirRadarControl.DROP_TARGET: m_Radar.DropChosen(); break;
		}
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_Radar || m_eControl != R3D_EAirRadarControl.POWER)
			return false;
		outName = "#R3D-UI_RadarOn";
		if (m_Radar.IsOn())
			outName = "#R3D-UI_RadarOff";
		return true;
	}

	override bool CanBeShownScript(IEntity user)
	{
		if (!m_Radar)
			return false;
		if (!m_sSlot.IsEmpty() && (!m_MFD || m_MFD.GetPageName(m_sSlot, m_MFD.GetSetPage(m_sSlot)) != m_sPage))
			return false;
		if (m_eControl == R3D_EAirRadarControl.POWER)
			return true;
		if (m_eControl >= R3D_EAirRadarControl.NEXT_TARGET && !m_Radar.CanTrack())
			return false;
		return m_Radar.IsWorking();
	}

	//! The game asks this again on the server before it performs the action
	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.CREW);
		if (why.IsEmpty() && (!m_Radar || m_Radar.IsDestroyed() || !CanBeShownScript(user)))
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty() && m_eControl == R3D_EAirRadarControl.RANGE_UP && !m_Radar.CanStepScale(1))
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty() && m_eControl == R3D_EAirRadarControl.RANGE_DOWN && !m_Radar.CanStepScale(-1))
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
