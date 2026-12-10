[ComponentEditorProps(category: "R3D/Vehicles", description: "Holds one light type off unless every listed signal is at most a limit, e.g. landing lights on gear doors that only work with the gear down")]
class R3D_LightInterlockComponentClass : ScriptComponentClass
{
}

//! Authority-side interlock: while any signal is above m_fMaxValue the light type is forced off. If it was on (or
//! switched on meanwhile), it comes back on once every signal is within the limit again. Light state replicates
//! through the light manager, so only the server checks.
class R3D_LightInterlockComponent : ScriptComponent
{
	[Attribute("9", UIWidgets.ComboBox, "Light type held off (9 = HiBeam, the landing lights)", enums: ParamEnumArray.FromEnum(ELightType))]
	protected ELightType m_eLightType;

	[Attribute("", desc: "Vehicle signals that must all be at most Max Value for the lights to work, e.g. GearMainL GearMainR")]
	protected ref array<string> m_aSignals;

	[Attribute("5", desc: "Highest signal value that still allows the lights, e.g. 5 deg of a gear that reads 0 down and 90 up")]
	protected float m_fMaxValue;

	[Attribute("0.25", desc: "Seconds between checks")]
	protected float m_fCheckInterval;

	protected BaseLightManagerComponent m_Lights;
	protected SignalsManagerComponent m_Signals;
	protected ref array<int> m_aSignalIdx = {};
	protected bool m_bWanted;

	//------------------------------------------------------------------------------------------------
	//! True while the interlock lets the lights work
	bool IsAllowed()
	{
		if (!m_Signals || !m_aSignals)
			return true;

		if (m_aSignalIdx.Count() != m_aSignals.Count())
		{
			m_aSignalIdx.Clear();
			foreach (string name : m_aSignals)
				m_aSignalIdx.Insert(m_Signals.FindSignal(name));
		}

		foreach (int idx : m_aSignalIdx)
		{
			if (idx >= 0 && m_Signals.GetSignalValue(idx) > m_fMaxValue)
				return false;
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		if (!m_Lights)
			return;

		bool on = m_Lights.GetLightsState(m_eLightType);
		if (!IsAllowed())
		{
			if (on)
			{
				m_bWanted = true;
				m_Lights.SetLightsState(m_eLightType, false);
			}
			return;
		}

		if (m_bWanted)
		{
			m_bWanted = false;
			if (!on)
				m_Lights.SetLightsState(m_eLightType, true);
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!Replication.IsServer())
			return;

		m_Lights = BaseLightManagerComponent.Cast(owner.FindComponent(BaseLightManagerComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (m_Lights)
			GetGame().GetCallqueue().CallLater(Check, Math.Max(m_fCheckInterval, 0.05) * 1000, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
		super.OnDelete(owner);
	}
}