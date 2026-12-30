class ADM_FixedWingSimulationSystem: GameSystem
{
	protected bool m_bUpdating = false;
	protected ref array<ADM_FixedWingSimulation> m_Components = {};
	protected bool m_bGaps;	// an entry was let go during the update: its place is empty until the update is over
	
	// Current world system API: systems without InitInfo() are abstract and never created.
	// PostSimulatePhysics matches the legacy "SystemPoints 256" (bit 8) from ChimeraSystemsConfig.conf.
	override static void InitInfo(WorldSystemInfo outInfo)
	{
		super.InitInfo(outInfo);
		outInfo.SetAbstract(false).AddPoint(WorldSystemPoint.PostSimulatePhysics);
	}

	override void OnUpdatePoint(WorldUpdatePointArgs args)
	{
		float timeSlice = GetWorld().GetPhysicsTimeSlice();
		
		// an aircraft that joins during the update is first simulated in the next one
		m_bUpdating = true;
		for (int i = 0, count = m_Components.Count(); i < count; i++)
		{
			ADM_FixedWingSimulation comp = m_Components[i];
			if (comp)
				comp.Simulate(timeSlice);
			else
				m_bGaps = true;	// let go in this update, or deleted without telling
		}
		m_bUpdating = false;

		if (!m_bGaps)
			return;
		m_bGaps = false;
		for (int k = m_Components.Count() - 1; k >= 0; k--)
		{
			if (!m_Components[k])
				m_Components.Remove(k);
		}
	}
	
	override protected void OnDiag(float timeSlice)
	{
		DbgUI.Begin("ADM_FixedWingSimulationSystem");
		
		DbgUI.Text("Items: " + m_Components.Count());
		
		if (DbgUI.Button("Dump active components"))
		{
			foreach (ADM_FixedWingSimulation comp: m_Components)
			{
				if (comp)
					Print(comp.GetOwner(), LogLevel.NORMAL);
			}
		}
		
		DbgUI.End();
	}
	
	//! See ADM_FixedWingSimulation.SetPropTurnScale
	void TakePropTurnScale()
	{
		foreach (ADM_FixedWingSimulation comp : m_Components)
		{
			if (comp)
				comp.TakePropTurnScale();
		}
	}

	void Register(ADM_FixedWingSimulation component)
	{
		//About to be deleted
		if (!component || !component.GetOwner())
			return;
		if (component.GetOwner().IsDeleted() || (component.GetOwner().GetFlags() & EntityFlags.USER5))
			return;
		
		if (m_Components.Find(component) != -1)
			return;
		
		m_Components.Insert(component);
	}
	
	void Unregister(ADM_FixedWingSimulation component)
	{
		int idx = m_Components.Find(component);
		if (idx == -1)
			return;
		
		if (m_bUpdating)
		{
			// the places of the others must not move now. Left empty, so joining again in this update adds it anew
			m_Components[idx] = null;
			m_bGaps = true;
		}
		else
			m_Components.Remove(idx);
	}
}