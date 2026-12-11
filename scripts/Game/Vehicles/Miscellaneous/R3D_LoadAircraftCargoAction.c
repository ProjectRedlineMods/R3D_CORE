class R3D_LoadableCargoSlot : EntitySlotInfo {};

class R3D_LoadableCargoComponentClass : ScriptComponentClass {}

//! Marks something that is not a vehicle (a 463L pallet) as cargo an aircraft can load, and airdrop
class R3D_LoadableCargoComponent : ScriptComponent
{
	[Attribute("Pallet", desc: "Name shown in the load action")]
	protected string m_sDisplayName;

	string GetDisplayName()
	{
		return m_sDisplayName;
	}
}

class R3D_LoadAircraftCargoAction : ScriptedUserAction
{
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	SlotManagerComponent m_SlotManager;
	R3D_LoadableCargoSlot m_TargetSlot;
	
	[Attribute()]
	string RampBoneName;
	int RampBone = -1;
	float RampBoneAngleDeg = 0.0;
	
	[Attribute()]
	string SlotName; // TODO does nothing, would be needed for multi slots
	
	[Attribute()]
	vector LoadingPos;
	
	[Attribute("5.0")]
	float MaxLoadDist;
	
	IEntity loadTarget = null;	// menu text only (the player's machine)
	
	void UpdateRampBoneAngle()
	{
		// And you may ask yourself: Why is this necessary? We use a smoothing variable that isn't exposed for the animation.
		// So, the only true reference on where the door is (outside the anim graph) is the bone.
		IEntity owner = GetOwner();
		vector mat[4];
		owner.GetAnimation().GetBoneMatrix(RampBone, mat);
		vector angles = Math3D.MatrixToAngles(mat);
		RampBoneAngleDeg = angles[1];
	}
	
	bool IsRampOpen()
	{
		return (RampBoneAngleDeg > -38.0); // Hack: C130 FLIGHT POS is -37.47
	}
	
	bool IsRampGrounded()
	{
		return (RampBoneAngleDeg > -23.0); // Hack: C130 OPEN POS is -22.47
	}
	
	ref array<IEntity> targets = {};
	bool QueryCallback(IEntity e)
	{
		if (e == GetOwner() || e.GetParent())
			return true;
		if (e.Type().IsInherited(BaseVehicle) || e.FindComponent(R3D_LoadableCargoComponent))
			targets.Insert(e);
		return true;
	}
	
	IEntity GetBestTarget()
	{
		targets.Clear();
		
		vector LoadWorldPos = GetOwner().CoordToParent(LoadingPos);
		
		GetGame().GetWorld().QueryEntitiesBySphere(LoadWorldPos, MaxLoadDist, QueryCallback);
		IEntity closest = null;
		float closest_dist = float.MAX;
		foreach (IEntity t : targets)
		{
			// kind of assuming t is in world space here, which is an okay-ish assumption
			float dist = vector.Distance(LoadWorldPos, t.GetOrigin());
			if (closest_dist > dist)
			{
				closest = t;
				closest_dist = dist;
			}
		}
		return closest;
	}
	
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
		m_SlotManager = SlotManagerComponent.Cast(pOwnerEntity.FindComponent(SlotManagerComponent));
		RampBone = pOwnerEntity.GetAnimation().GetBoneIndex(RampBoneName);
	}
	
	//------------------------------------------------------------------------------------------------
	//! The cargo slot (found once)
	R3D_LoadableCargoSlot GetCargoSlot()
	{
		if (m_TargetSlot || !m_SlotManager)
			return m_TargetSlot;
		array<EntitySlotInfo> slots = {};
		m_SlotManager.GetSlotInfos(slots);
		foreach (EntitySlotInfo s : slots)
		{
			if (R3D_LoadableCargoSlot.Cast(s))
				m_TargetSlot = R3D_LoadableCargoSlot.Cast(s); // This is my slot, it was made for me
		}
		return m_TargetSlot;
	}

	//! What is in the cargo slot now. Read from the slot itself, not remembered by this action, so every machine
	//! (and a player who joins later) sees the same thing as the server.
	IEntity GetCurrentCargo()
	{
		R3D_LoadableCargoSlot slot = GetCargoSlot();
		if (!slot)
			return null;
		return slot.GetAttachedEntity();
	}

	//------------------------------------------------------------------------------------------------
	//! Runs on the server. The vehicle to load is chosen here, from where things are on the server: the target the
	//! player's menu showed only exists on the player's machine.
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// the server moves the cargo; the slot's attachment reaches every machine (run everywhere, a machine that
		// saw the slot differently could load where the server unloads)
		if (!Replication.IsServer())
			return;
		R3D_LoadableCargoSlot slot = GetCargoSlot();
		if (!slot || !slot.IsEnabled()) return;
		
		IEntity curCargo = slot.GetAttachedEntity();
		if (curCargo) {
			slot.DetachEntity(true);
			UpdateRampBoneAngle();
			if (IsRampGrounded()) { // For now, if we have cargo on the ground, just move it out. In flight, leave it be for physics to handle.
				vector LoadWorldPos = GetOwner().CoordToParent(LoadingPos);
				curCargo.SetOrigin(LoadWorldPos);
			}
			// Clear mass if we have the component. TODO: This will reset other pylon masses...
			R3D_DynamicMassComponent mcmp = R3D_DynamicMassComponent.Cast(pOwnerEntity.FindComponent(R3D_DynamicMassComponent));
			if (mcmp) {
				mcmp.ResetInitialMassProperties();
			}
			return;
		}

		IEntity target = GetBestTarget();
		if (!target || !target.GetPhysics())
			return;
		float mass = target.GetPhysics().GetMass();
		R3D_AircraftMassComponent weight = R3D_AircraftMassComponent.Cast(pOwnerEntity.GetRootParent().FindComponent(R3D_AircraftMassComponent));
		if (weight && !weight.CanCarry(mass))
			return;
		R3D_DynamicMassComponent dyn = R3D_DynamicMassComponent.Cast(pOwnerEntity.FindComponent(R3D_DynamicMassComponent));
		if (dyn) {
			dyn.AddMass(mass, "0 1.5 0"); // TODO hack for now, get the actual slot pos later
		}
		slot.AttachEntity(target);
	}
	
	//------------------------------------------------------------------------------------------------
	//! Menu text only (the player's machine); the vehicle shown here is chosen again on the server
	override bool GetActionNameScript(out string outName)
	{
		if (GetCurrentCargo()) {
			outName = "Unload Vehicle";
			return true;
		}
		
		loadTarget = GetBestTarget();
		outName = "Load Vehicle (None)";
		if (loadTarget) {
			SCR_EditableVehicleComponent editinfo = SCR_EditableVehicleComponent.Cast(loadTarget.FindComponent(SCR_EditableVehicleComponent));
			R3D_LoadableCargoComponent cargo = R3D_LoadableCargoComponent.Cast(loadTarget.FindComponent(R3D_LoadableCargoComponent));
			if (editinfo)
				outName = string.Format("Load Vehicle (%1)", editinfo.GetDisplayName());
			else if (cargo)
				outName = string.Format("Load Cargo (%1)", cargo.GetDisplayName());
			else
				outName = "Load Vehicle (Unknown)";
		}
		
		return true;
	}
	
	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		UpdateRampBoneAngle();
		
		if (GetCurrentCargo())
			return IsRampOpen();
		
		if (!IsRampGrounded())
			return false;
		IEntity target = GetBestTarget();
		if (!target)
			return false;
		// within the aircraft's maximum payload
		R3D_AircraftMassComponent weight = R3D_AircraftMassComponent.Cast(GetOwner().GetRootParent().FindComponent(R3D_AircraftMassComponent));
		if (weight && target.GetPhysics() && !weight.CanCarry(target.GetPhysics().GetMass()))
		{
			SetCannotPerformReason("Over maximum payload");
			return false;
		}
		return true;
	}
		override bool CanBeShownScript(IEntity user)
	{
		// TODO: Check for JM/Pilot role to prevent people from trolling and throwing cargo out, lol
		// in flight the cargo leaves under a canopy (R3D_AirdropCargoAction), not by letting go of it
		R3D_ParatroopDropComponent drop = R3D_ParatroopDropComponent.Cast(GetOwner().GetRootParent().FindComponent(R3D_ParatroopDropComponent));
		if (GetCurrentCargo() && drop && drop.IsAirborne())
			return false;
		return true;
	}
}