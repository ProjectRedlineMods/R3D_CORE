[BaseContainerProps()]
class R3D_RampState
{
	[Attribute(desc: "What scripts and missions call it")]
	string Name;

	[Attribute("", desc: "Shown in the action menu, text or #key; empty: Name", uiwidget: UIWidgets.LocaleEditBox)]
	string DisplayName;
	
	[Attribute()]
	float RampAngle;
	
	[Attribute()]
	bool CanSetInFlight;

	[Attribute("", desc: "Optional second signal set along with this state, e.g. the upper cargo door opening when the ramp goes down")]
	string LinkedSignal;

	[Attribute("0", desc: "Value LinkedSignal is set to")]
	float LinkedValue;
}

class R3D_ToggleAircraftRampAction : ScriptedUserAction
{
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	
	[Attribute()]
	string m_sSignal;
	
	[Attribute()]
	string m_RampName;
	
	[Attribute("", UIWidgets.Object)]
	ref array<ref R3D_RampState> m_RampStates;
	
	[Attribute()]
	int m_DefaultState = 0;
	
	int m_CountFlightStates = 0;

	int m_CurrentState = 0;

	protected SignalsManagerComponent m_Signals;
	protected int m_iSignal = -1;

	//! The state whose angle is nearest the value the ramp was last set to: that value is replicated, so every machine
	//! and every context this action is listed in (inside the cargo bay, outside at the tail) agrees on the ramp's state
	int CurrentState()
	{
		if (!m_Signals || !m_RampStates || m_RampStates.IsEmpty())
			return m_CurrentState;

		if (m_iSignal < 0)
			m_iSignal = m_Signals.FindSignal(m_sSignal);
		if (m_iSignal < 0)
			return m_CurrentState;

		float value = GetValue();
		int best = m_CurrentState;
		float bestDiff = float.MAX;
		foreach (int i, R3D_RampState state : m_RampStates)
		{
			float diff = Math.AbsFloat(state.RampAngle - value);
			if (diff < bestDiff)
			{
				bestDiff = diff;
				best = i;
			}
		}

		return best;
	}

	//! False for a prefab with no ramp states or without the airplane controller: the action then does nothing
	//! and is not shown, instead of indexing an empty list (modulo zero in NextState) or calling a null controller
	protected bool IsSetUp()
	{
		return m_AirplaneController && m_RampStates && !m_RampStates.IsEmpty();
	}

	int NextState(int from, bool inflight)
	{
		if (!m_RampStates || m_RampStates.IsEmpty())
			return -1;

		// a negative index would stay negative through the modulo
		if (from < 0)
			from = 0;

		int idx = (from + 1) % m_RampStates.Count();
		if (inflight)
		{
			if (m_CountFlightStates < 1)
				return -1;
			
			// Cycle until we find a state that can be set
			for (int i = 0; !m_RampStates[idx].CanSetInFlight && i < m_RampStates.Count(); i++)
				idx = (idx + 1) % m_RampStates.Count();
		}
		
		return idx;
	}
	
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
		m_Signals = SignalsManagerComponent.Cast(pOwnerEntity.FindComponent(SignalsManagerComponent));
		if (m_RampStates)
		{
			foreach (auto state : m_RampStates)
			{
				if (state.CanSetInFlight)
					m_CountFlightStates += 1;
			}
		}
		
		if (!IsSetUp())
		{
			Print(string.Format("R3D_ToggleAircraftRampAction: %1 has no ramp states or no ADM_AirplaneControllerComponent, action disabled", pOwnerEntity), LogLevel.WARNING);
			return;
		}

		// A default state outside the list falls back to the first state
		m_CurrentState = m_DefaultState;
		if (!m_RampStates.IsIndexValid(m_CurrentState))
		{
			Print(string.Format("R3D_ToggleAircraftRampAction: default state %1 is not in the state list of %2, using 0", m_DefaultState, pOwnerEntity), LogLevel.WARNING);
			m_CurrentState = 0;
		}

		if (Replication.IsServer())
		{
			m_AirplaneController.Rpc_Server_SetSignalValue(m_sSignal, m_RampStates[m_CurrentState].RampAngle);
		}
	}

	//! The vehicle moves: only states marked CanSetInFlight can be chosen. Without physics it counts as standing.
	protected bool IsMoving()
	{
		Physics physics = GetOwner().GetPhysics();
		return physics && physics.GetVelocity().LengthSq() > 1;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!IsSetUp())
			return;

		int idx = NextState(CurrentState(), IsMoving());
		if (idx < 0) return;
		if (Replication.IsServer() && !m_AirplaneController.TakeAction())
			return;
		m_CurrentState = idx;
		if (Replication.IsServer())
		{
			m_AirplaneController.Rpc_Server_SetSignalValue(m_sSignal, m_RampStates[idx].RampAngle);
			if (!m_RampStates[idx].LinkedSignal.IsEmpty())
				m_AirplaneController.Rpc_Server_SetSignalValue(m_RampStates[idx].LinkedSignal, m_RampStates[idx].LinkedValue);
		}
	}
	
	//! Server: move the ramp to the named state (e.g. "Down", "Closed"); its target value, or -1 if no such state
	float SetStateByName(string name)
	{
		if (!m_RampStates || !Replication.IsServer())
			return -1;
		foreach (int i, R3D_RampState state : m_RampStates)
		{
			if (state.Name != name)
				continue;
			m_CurrentState = i;
			m_AirplaneController.Rpc_Server_SetSignalValue(m_sSignal, state.RampAngle);
			if (!state.LinkedSignal.IsEmpty())
				m_AirplaneController.Rpc_Server_SetSignalValue(state.LinkedSignal, state.LinkedValue);
			return state.RampAngle;
		}
		return -1;
	}

	//! Where the ramp was last sent. Not read from the signal alone: with a pilot aboard the server's copy falls to 0
	float GetValue()
	{
		if (!m_Signals)
			return -1;
		if (m_iSignal < 0)
			m_iSignal = m_Signals.FindSignal(m_sSignal);
		if (m_iSignal < 0)
			return -1;
		float value = m_Signals.GetSignalValue(m_iSignal);
		if (m_AirplaneController)
			value = m_AirplaneController.GetSetSignal(m_sSignal, value);
		return value;
	}

	string GetSignalName()
	{
		return m_sSignal;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		// an AI-only aircraft (e.g. a supply flight): its crew works the ramp, not players
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(GetOwner().FindComponent(R3D_AutopilotComponent));
		if (ap && ap.IsNoBoarding())
		{
			SetCannotPerformReason("#R3D-UI_CrewOnly");
			return false;
		}
		// standing: anyone, from inside or behind it. Moving: the crew
		R3D_ECrewRole who = R3D_ECrewRole.ANYONE;
		if (IsMoving())
			who = R3D_ECrewRole.CREW;
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, who);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!IsSetUp())
			return false;

		int idx = NextState(CurrentState(), IsMoving());
		if (idx < 0) return false;
		string shown = m_RampStates[idx].DisplayName;
		if (shown.IsEmpty())
			shown = m_RampStates[idx].Name;
		outName = WidgetManager.Translate("#R3D-UI_Set", WidgetManager.Translate(m_RampName), WidgetManager.Translate(shown));
		return true;
	}
	
	override bool CanBeShownScript(IEntity user)
	{
		return IsSetUp(); // TODO: Would be better to have a check for hydraulics here
	}
}