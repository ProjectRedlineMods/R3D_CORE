[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sCollider")]
class R3D_PoseCollider
{
	[Attribute("", UIWidgets.EditBox, "Collider name in the vehicle's own model, e.g. UCX_Ramp_Main")]
	string m_sCollider;

	[Attribute("", UIWidgets.EditBox, "Vehicle signal that moves the part, e.g. RampMain")]
	string m_sSignal;

	[Attribute("0", UIWidgets.EditBox, "Signal value of the pose the collider was modelled in, e.g. 0 for a ramp modelled down")]
	float m_fModelledValue;

	[Attribute("1", UIWidgets.EditBox, "The collider collides only while the signal is within this distance of the modelled value")]
	float m_fTolerance;

	int m_iGeom = -1;
	int m_iSignal = -1;
	int m_iLayers;		// the collider's own layers, as built from the model
	int m_iState = -1;	// -1 unknown, 0 off, 1 on
}

[ComponentEditorProps(category: "R3D/Vehicles", description: "Switches body colliders of moving parts (ramps, hatches) on only while the part is in the pose they were modelled in")]
class R3D_PoseColliderComponentClass : ScriptGameComponentClass
{
}

//! A collider inside the vehicle's own model stays in the pose it was modelled in: it does not follow animated
//! bones. For a part that moves (a cargo ramp modelled down) such a collider is only right while the part is in
//! that pose; anywhere else it is an invisible obstacle (a lowered-ramp collider dragging on the runway with the
//! ramp closed). This component removes each listed collider from all collision while its signal is away from the
//! modelled pose and restores the model's own layers when the part returns to it.
//! Runs on every machine from the replicated signals, so the server simulation and the clients agree.
class R3D_PoseColliderComponent : ScriptGameComponent
{
	[Attribute("", UIWidgets.Object, "Body colliders of moving parts and the signals that move them")]
	protected ref array<ref R3D_PoseCollider> m_aColliders;

	protected SignalsManagerComponent m_Signals;
	protected bool m_bBound;

	//------------------------------------------------------------------------------------------------
	//! A plain ScriptComponent gets no EOnFrame on a remote proxy (see R3D_AircraftFrameComponent), so a passenger
	//! of an aircraft another machine owns kept every collider in its modelled pose. The frame code only switches
	//! the local collision layers of the listed colliders from the replicated signals, which is right on every machine.
	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!m_aColliders || m_aColliders.IsEmpty())
			return;

		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (!m_Signals)
			return;

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! Physics is created after OnPostInit, so the colliders are looked up on the first frame
	protected bool Bind(IEntity owner)
	{
		Physics physics = owner.GetPhysics();
		if (!physics)
			return false;

		m_bBound = true;
		foreach (R3D_PoseCollider pc : m_aColliders)
		{
			pc.m_iGeom = physics.GetGeom(pc.m_sCollider);
			if (pc.m_iGeom < 0)
			{
				Print(string.Format("R3D_PoseColliderComponent: no collider %1 on %2", pc.m_sCollider, owner), LogLevel.WARNING);
				continue;
			}

			pc.m_iLayers = physics.GetGeomInteractionLayer(pc.m_iGeom);
			pc.m_iSignal = m_Signals.FindSignal(pc.m_sSignal);
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bBound && !Bind(owner))
			return;

		Physics physics = owner.GetPhysics();
		if (!physics)
			return;

		foreach (R3D_PoseCollider pc : m_aColliders)
		{
			if (pc.m_iGeom < 0)
				continue;

			if (pc.m_iSignal < 0)
			{
				pc.m_iSignal = m_Signals.FindSignal(pc.m_sSignal);
				if (pc.m_iSignal < 0)
					continue;
			}

			int state = 0;
			if (Math.AbsFloat(m_Signals.GetSignalValue(pc.m_iSignal) - pc.m_fModelledValue) <= pc.m_fTolerance)
				state = 1;

			if (state == pc.m_iState)
				continue;

			pc.m_iState = state;
			if (state == 1)
				physics.SetGeomInteractionLayer(pc.m_iGeom, pc.m_iLayers);
			else
				physics.SetGeomInteractionLayer(pc.m_iGeom, 0);
		}
	}
}
