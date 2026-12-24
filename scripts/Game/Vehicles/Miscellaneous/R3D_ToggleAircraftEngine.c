//! What must be on before an engine starts
enum R3D_EStartNeeds
{
	APU,		//!< the APU running
	BATTERY,	//!< electrical power
	NOTHING
}

class R3D_ToggleAircraftEngineAction : ScriptedUserAction
{
	[Attribute(defvalue: "-1")]
	int idx;

	[Attribute("0", UIWidgets.ComboBox, "What must be on before the engine starts (stopping it is always possible)", enums: ParamEnumArray.FromEnum(R3D_EStartNeeds))]
	protected R3D_EStartNeeds m_eStartNeeds;
	
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
	}
	
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_AirplaneController || !WhyNotSwitch().IsEmpty() || !m_AirplaneController.TakeAction())
			return;
		if (idx >= 0)
		{
			m_AirplaneController.Rpc_Server_ToggleEngine(idx);
			return;
		}
		// one switch for every engine does what its label says to all of them: stops the running ones, or starts them
		bool on = IsAnyOn();
		foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
		{
			if (engine.GetEngineStatus() == on)
				m_AirplaneController.Rpc_Server_ToggleEngine(engine.GetIndex());
		}
	}

	//! Any engine of this switch running
	protected bool IsAnyOn()
	{
		foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
		{
			if ((idx < 0 || engine.GetIndex() == idx) && engine.GetEngineStatus())
				return true;
		}
		return false;
	}
	
	override bool GetActionNameScript(out string outName)
	{
		if (IsAnyOn())
		{
			outName = "Stop Engine";
			if (idx != -1) outName += string.Format(" %1", idx);
		}
		else
		{
			outName = "Start Engine";
			if (idx != -1) outName += string.Format(" %1", idx);
		}
		return true;
	}
	
	//! Why the switch does nothing now, "" when it works. Asked again on the server. An aircraft with start rules that the
	//! setting above does not cover overrides this.
	protected string WhyNotSwitch()
	{
		if (!m_AirplaneController)
			return "Not available";
		if (IsAnyOn())
			return "";
		// one switch for every engine (idx -1) still works for the good ones when another has failed
		string why = "Not available";
		foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
		{
			if (idx >= 0 && engine.GetIndex() != idx)
				continue;
			if (engine.IsFailed())
				why = "Engine damaged";
			else if (!engine.HasFuel())
				why = "No fuel";
			else
			{
				why = "";
				break;
			}
		}
		if (!why.IsEmpty())
			return why;
		if (m_eStartNeeds == R3D_EStartNeeds.APU && !m_AirplaneController.GetAPUStatus())
			return "APU not running";
		if (m_eStartNeeds == R3D_EStartNeeds.BATTERY && !m_AirplaneController.GetPowerStatus())
			return "Battery off";
		return "";
	}

	//! The pilots' switch. Aircraft mods with other start rules ask this first.
	protected bool IsAllowed(IEntity user)
	{
		string crew = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		if (crew.IsEmpty())
			return true;
		SetCannotPerformReason(crew);
		return false;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!IsAllowed(user))
			return false;
		string why = WhyNotSwitch();
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
	
	override bool CanBeShownScript(IEntity user)
	{
		return true;
	}
}