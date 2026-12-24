class R3D_DynamicMassPoint
{
	float mass;
	vector position;
	
	void R3D_DynamicMassPoint(float m, vector p)
	{
		mass = m;
		position = p;
	}
}

class R3D_DynamicMassComponentClass : ScriptComponentClass {}
class R3D_DynamicMassComponent : ScriptComponent 
{
	private IEntity m_Owner;
	private RplComponent m_RplComponent;
	
	private float m_fInitialMass;
	private vector m_vInitialCenterOfMass;
	//private vector m_vInitialInertiaTensor[4];
	
	private ref array<ref R3D_DynamicMassPoint> m_DynamicMassPoints = {};
	
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		
		SetEventMask(owner, EntityEvent.SIMULATE);
		
		m_Owner = owner;
		Physics physics = owner.GetPhysics();
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		
		if (!physics) return;
		m_fInitialMass = physics.GetMass();
		m_vInitialCenterOfMass = physics.GetCenterOfMass();
		//m_Physics.GetInertiaTensor(m_vInitialInertiaTensor);
	}
	
	void AddMass(float mass, vector localPos)
	{
		m_DynamicMassPoints.Insert(new R3D_DynamicMassPoint(mass, localPos));
		ADM_FixedWingSimulation sim = ADM_FixedWingSimulation.Cast(m_Owner.FindComponent(ADM_FixedWingSimulation));
		if (sim)
			sim.Wake();	// a parked aircraft sleeps: it has to sit down on its wheels again
	}
	
	// Go back to initial state
	void ResetInitialMassProperties()
	{
		m_DynamicMassPoints.Clear();
		Physics physics = m_Owner.GetPhysics();
		if (physics)
			physics.SetMass(m_fInitialMass);
		
		// TODO: reset center of mass when Physics::SetCenterOfMass() exists
		//m_Physics.SetCenterOfMass(m_vInitialCenterOfMass);
		
		// TODO: reset interia tensor when Physics::GetInertiaTensor() exists
		//m_Physics.SetInertiaTensorV(m_vInitialInertiaTensor);
	}
	
	static void GetAllChildren(notnull IEntity parent, notnull out array<IEntity> entityArray, bool recursive = false)
    {
        IEntity child = parent.GetChildren();
        while (child)
        {
            entityArray.Insert(child);
            if (recursive)
                GetAllChildren(child, entityArray, true);
            
            child = child.GetSibling();
        }
    }
	
	void UpdateRecursiveMassProperties()
	{
		// If this object has any parent with R3D_DynamicMassComponent then we should reset the mass properties for this object and tell the top-most parent to update its mass properties
		ResetInitialMassProperties();
		
		bool parentWithDynamicMass = false;
		IEntity parent = m_Owner.GetParent();
		while (parent)
		{
			R3D_DynamicMassComponent dynamicMass = R3D_DynamicMassComponent.Cast(parent.FindComponent(R3D_DynamicMassComponent));
			if (dynamicMass)
			{
				parentWithDynamicMass = true;
				dynamicMass.UpdateRecursiveMassProperties();
				break;
			}
			parent = parent.GetParent();
		}
		
		if (parentWithDynamicMass)
			return;
		
		// Iterate children and siblings recursively to account for all possible mass
		ref array<IEntity> children = {};
		GetAllChildren(m_Owner, children, true);
		
		foreach (IEntity child : children)
		{
			Physics childPhysics = child.GetPhysics();
			if (childPhysics)
			{
				float mass = childPhysics.GetMass();
				vector localPos = m_Owner.CoordToLocal(child.GetOrigin());
				
				m_DynamicMassPoints.Insert(new R3D_DynamicMassPoint(mass, localPos));
			}
		}
		
		float additionalMass = 0;
		foreach (R3D_DynamicMassPoint dynamicMassPoint : m_DynamicMassPoints)
		{
			additionalMass += dynamicMassPoint.mass;
		}
		
		Physics physics = m_Owner.GetPhysics();
		if (physics)
			physics.SetMass(m_fInitialMass + additionalMass);
	}
	
	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		Physics physics = owner.GetPhysics();
		if (!physics || !physics.IsActive() || !m_RplComponent || !m_RplComponent.IsOwner())
			return;
		
		// Add torque to body to account for mass points
		foreach (R3D_DynamicMassPoint massPoint : m_DynamicMassPoints)
		{
			vector worldPos = owner.CoordToParent(massPoint.position);
			vector force = massPoint.mass * Physics.VGravity;
			physics.ApplyImpulseAt(worldPos, force * timeSlice);
		}
	}
}