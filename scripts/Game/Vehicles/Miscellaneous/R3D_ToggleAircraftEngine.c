class R3D_ToggleAircraftEngineAction : ScriptedUserAction
{
	[Attribute(defvalue: "-1")]
	int idx;
	
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
	}
	
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_AirplaneController || !m_AirplaneController.TakeAction())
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
		// one switch for every engine (idx -1) still works for the good ones when another has failed
		bool usable;
		string why;
		foreach (ADM_EngineComponent engine : m_AirplaneController.GetEngines())
		{
			if (idx >= 0 && engine.GetIndex() != idx)
				continue;
			if (engine.GetEngineStatus() || (!engine.IsFailed() && engine.HasFuel()))
				usable = true;
			else if (engine.IsFailed())
				why = "Engine damaged";
			else if (why.IsEmpty())
				why = "No fuel";
		}
		if (!usable && !why.IsEmpty())
		{
			SetCannotPerformReason(why);
			return false;
		}
		// the APU is needed to start an engine, not to stop one
		if (IsAnyOn())
			return true;
		return m_AirplaneController.GetAPUStatus();
	}
	
	override bool CanBeShownScript(IEntity user)
	{
		return true;
	}
}