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

//! Loads the nearest vehicle (or R3D_LoadableCargoComponent cargo) behind the ramp into the aircraft's cargo slot
//! (R3D_LoadableCargoSlot), and unloads it. The aircraft needs an R3D_AircraftCargoComponent, which keeps the load the
//! same on every machine. The ramp is read from its bone, which follows the animation (the ramp
//! signal jumps straight to its target): loading needs the ramp down on the ground, unloading needs it open. Set the
//! two bone angles for your aircraft; with no ramp bone the action works whatever the ramp does.
class R3D_LoadAircraftCargoAction : ScriptedUserAction
{
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	protected R3D_AircraftCargoComponent m_Cargo;
	
	[Attribute(desc: "Ramp bone read to tell whether the ramp is down or open; empty: no ramp check")]
	string RampBoneName;
	TNodeId RampBone = -1;	// a bone id (any value but -1), not a small index
	protected bool m_bRampSetupError;	// a ramp bone is named but not found, or the two angles are equal: refuse
	float RampBoneAngleDeg = 0.0;

	[Attribute("0", desc: "Ramp bone angle (degrees, as Math3D.MatrixToAngles gives its second value) from which the ramp counts as open, for unloading: the lowest open position in flight")]
	float RampOpenAngle;

	[Attribute("0", desc: "Ramp bone angle (degrees) from which the ramp counts as down on the ground, for loading; further from the closed position than RampOpenAngle")]
	float RampDownAngle;

	[Attribute(desc: "Point behind the ramp, model space, where cargo is looked for and unloaded to")]
	vector LoadingPos;

	[Attribute("5.0", desc: "Cargo within this distance of LoadingPos can be loaded, metres")]
	float MaxLoadDist;
	
	IEntity loadTarget = null;	// menu text only (the player's machine)
	
	void UpdateRampBoneAngle()
	{
		if (RampBone == -1)
			return;
		// And you may ask yourself: Why is this necessary? We use a smoothing variable that isn't exposed for the animation.
		// So, the only true reference on where the door is (outside the anim graph) is the bone.
		IEntity owner = GetOwner();
		vector mat[4];
		owner.GetAnimation().GetBoneMatrix(RampBone, mat);
		vector angles = Math3D.MatrixToAngles(mat);
		RampBoneAngleDeg = angles[1];
	}
	
	//! The ramp bone has reached angle, coming from closed (the down angle lies beyond the open one)
	protected bool RampPast(float angle)
	{
		if (m_bRampSetupError)
			return false;
		if (RampBone == -1)
			return true;
		if (RampDownAngle >= RampOpenAngle)
			return RampBoneAngleDeg >= angle;
		return RampBoneAngleDeg <= angle;
	}

	//! Open far enough to unload
	bool IsRampOpen()
	{
		return RampPast(RampOpenAngle);
	}

	//! Down on the ground: cargo can be loaded, and unloaded cargo is set down behind the ramp
	bool IsRampGrounded()
	{
		return RampPast(RampDownAngle);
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
	
	static const float UNLOAD_LIFT = 0.25;	// m above the ground: lower things (a kerb, the runway's own mesh) are not in the way
	protected bool m_bBlocked;

	protected bool BlocksUnload(IEntity e)
	{
		if (e == GetOwner() || e.GetParent())
			return true;
		if (e.Type().IsInherited(BaseVehicle) || ChimeraCharacter.Cast(e) || e.FindComponent(R3D_LoadableCargoComponent))
			m_bBlocked = true;
		return !m_bBlocked;
	}

	//! For the trace: everything but the aircraft and what is on it
	protected bool IsInTheWay(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		return e.GetRootParent() != GetOwner().GetRootParent();
	}

	//! Something solid, a vehicle, a pallet or a person is where the cargo would be set down (the cargo's own size)
	protected bool IsUnloadBlocked()
	
	{
		IEntity cargo = GetCurrentCargo();
		if (!cargo)
			return false;
		vector mins, maxs, mat[4];
		cargo.GetBounds(mins, maxs);
		cargo.GetWorldTransform(mat);
		mat[3] = GetOwner().CoordToParent(LoadingPos);
		m_bBlocked = false;
		GetGame().GetWorld().QueryEntitiesByOBB(mins, maxs, mat, BlocksUnload);
		if (m_bBlocked)
			return true;
		TraceOBB trace = new TraceOBB();
		for (int i = 0; i < 3; i++)
			trace.Mat[i] = mat[i];
		trace.Mins = mins;
		trace.Maxs = maxs;
		// the ground: the terrain, or what the aircraft itself stands on (a mesh above the terrain), sloping as it stands
		float ground = Math.Max(GetGame().GetWorld().GetSurfaceY(mat[3][0], mat[3][2]), GetOwner().CoordToParent(Vector(LoadingPos[0], -0.2, LoadingPos[2]))[1]);
		// from just above it, not from the cargo's own bottom: a vehicle's box leaves its wheels out
		trace.Mins[1] = Math.Min(ground + UNLOAD_LIFT - mat[3][1], maxs[1] - 0.1);
		trace.Start = mat[3];
		trace.Flags = TraceFlags.ENTS;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		trace.Exclude = cargo;
		GetGame().GetWorld().TracePosition(trace, IsInTheWay);
		return trace.TraceEnt != null;
	}

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
		m_Cargo = R3D_AircraftCargoComponent.Find(pOwnerEntity);
		if (!m_Cargo || !m_Cargo.GetSlot())
			Print(string.Format("R3D_LoadAircraftCargoAction on %1: the aircraft needs an R3D_AircraftCargoComponent and an R3D_LoadableCargoSlot; cargo loading is off", pOwnerEntity), LogLevel.ERROR);
		if (RampBoneName.IsEmpty())
			return;
		if (pOwnerEntity.GetAnimation())
			RampBone = pOwnerEntity.GetAnimation().GetBoneIndex(RampBoneName);
		if (RampBone == -1)
			m_bRampSetupError = true;
		else if (RampOpenAngle == RampDownAngle)
			m_bRampSetupError = true;
		if (m_bRampSetupError)
			Print(string.Format("R3D_LoadAircraftCargoAction on %1: ramp bone '%2' not found, or RampOpenAngle equals RampDownAngle; cargo loading is off", pOwnerEntity, RampBoneName), LogLevel.ERROR);
	}
	
	//------------------------------------------------------------------------------------------------
	//! The cargo slot, or null
	R3D_LoadableCargoSlot GetCargoSlot()
	{
		if (!m_Cargo)
			return null;
		return m_Cargo.GetSlot();
	}

	//! What is loaded now, the same on every machine (R3D_AircraftCargoComponent)
	IEntity GetCurrentCargo()
	{
		if (!m_Cargo)
			return null;
		return m_Cargo.GetCargo();
	}

	//------------------------------------------------------------------------------------------------
	// What the player set out to do goes with the action: when two start it together, the second does not undo the first
	protected bool m_bAsked;			// the server has been told
	protected bool m_bAskedUnload;

	override protected bool OnSaveActionData(ScriptBitWriter writer)
	{
		writer.WriteBool(m_bStartedLoaded);
		return true;
	}

	override protected bool OnLoadActionData(ScriptBitReader reader)
	{
		m_bAsked = reader.ReadBool(m_bAskedUnload);
		return true;
	}

	protected bool m_bStartedLoaded;	// the player's machine

	override void OnActionStart(IEntity pUserEntity)
	{
		super.OnActionStart(pUserEntity);
		m_bStartedLoaded = GetCurrentCargo() != null;
	}

	//------------------------------------------------------------------------------------------------
	//! Runs on the server. The vehicle to load is chosen here, from where things are on the server: the target the
	//! player's menu showed only exists on the player's machine.
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// the server loads and unloads; R3D_AircraftCargoComponent passes the load to every machine. The ramp is
		// checked again here, from where it is on the server.
		if (!Replication.IsServer() || !m_Cargo || IsInFlight() || R3D_CrewAccess.IsMoving(pOwnerEntity) || (m_AirplaneController && !m_AirplaneController.TakeAction()))
			return;
		R3D_LoadableCargoSlot slot = GetCargoSlot();
		if (!slot || !slot.IsEnabled()) return;
		bool asked = m_bAsked;
		m_bAsked = false;
		if (asked && m_bAskedUnload != (m_Cargo.GetCargo() != null))
			return;
		UpdateRampBoneAngle();

		if (m_Cargo.GetCargo()) {
			// down on the ground: half way it would be let go inside the hold
			if (!IsRampGrounded() || IsUnloadBlocked())
				return;
			IEntity curCargo = m_Cargo.ReleaseCargo();
			if (curCargo) {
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

		if (!IsRampGrounded())
			return;
		IEntity target = GetBestTarget();
		if (!target || !target.GetPhysics())
			return;
		float mass = target.GetPhysics().GetMass();
		R3D_AircraftMassComponent weight = R3D_AircraftMassComponent.Cast(pOwnerEntity.GetRootParent().FindComponent(R3D_AircraftMassComponent));
		if (weight && !weight.CanCarry(mass))
			return;
		if (!m_Cargo.SetCargo(target))
			return;
		R3D_DynamicMassComponent dyn = R3D_DynamicMassComponent.Cast(pOwnerEntity.FindComponent(R3D_DynamicMassComponent));
		if (dyn) {
			dyn.AddMass(mass, "0 1.5 0"); // TODO hack for now, get the actual slot pos later
		}
	}
	
	//------------------------------------------------------------------------------------------------
	//! Menu text only (the player's machine); the vehicle shown here is chosen again on the server
	override bool GetActionNameScript(out string outName)
	{
		if (GetCurrentCargo()) {
			outName = "#R3D-UI_UnloadVehicle";
			return true;
		}
		
		loadTarget = GetBestTarget();
		outName = "#R3D-UI_LoadVehicle";
		if (loadTarget) {
			SCR_EditableVehicleComponent editinfo = SCR_EditableVehicleComponent.Cast(loadTarget.FindComponent(SCR_EditableVehicleComponent));
			R3D_LoadableCargoComponent cargo = R3D_LoadableCargoComponent.Cast(loadTarget.FindComponent(R3D_LoadableCargoComponent));
			if (editinfo)
				outName = WidgetManager.Translate("#R3D-UI_LoadVehicle3", editinfo.GetDisplayName());
			else if (cargo)
				outName = WidgetManager.Translate("#R3D-UI_LoadCargo", cargo.GetDisplayName());
			else
				outName = "#R3D-UI_LoadVehicle2";
		}
		
		return true;
	}
	
	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		if (R3D_NoBoarding.Blocks(GetOwner()))
		{
			SetCannotPerformReason("#R3D-UI_AISupplyFlight");
			return false;
		}
		string who = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.ANYONE);
		if (who.IsEmpty() && IsInFlight())
			who = "#R3D-UI_NotInFlight";
		if (who.IsEmpty() && R3D_CrewAccess.IsMoving(GetOwner()))
			who = "#R3D-UI_StopTheAircraftFirst";
		if (!who.IsEmpty())
		{
			SetCannotPerformReason(who);
			return false;
		}
		UpdateRampBoneAngle();
		
		if (!IsRampGrounded())
			return false;
		if (GetCurrentCargo())
		{
			// unloading: what is loaded, not what stands behind the ramp
			if (!IsUnloadBlocked())
				return true;
			SetCannotPerformReason("#R3D-UI_ClearTheSpaceBehindTheRamp");
			return false;
		}
		IEntity target = GetBestTarget();
		if (!target)
			return false;
		string why = R3D_AircraftCargoComponent.WhyNotLoadable(target);
		if (!why.IsEmpty())
		{
			SetCannotPerformReason(why);
			return false;
		}
		// within the aircraft's maximum payload
		R3D_AircraftMassComponent weight = R3D_AircraftMassComponent.Cast(GetOwner().GetRootParent().FindComponent(R3D_AircraftMassComponent));
		if (weight && target.GetPhysics() && !weight.CanCarry(target.GetPhysics().GetMass()))
		{
			SetCannotPerformReason("#R3D-UI_OverMaximumPayload");
			return false;
		}
		return true;
	}
		override bool CanBeShownScript(IEntity user)
	{
		// in flight the cargo leaves under a canopy (R3D_AirdropCargoAction), not by letting go of it
		return !GetCurrentCargo() || !IsInFlight();
	}

	protected bool IsInFlight()
	{
		R3D_ParatroopDropComponent drop = R3D_ParatroopDropComponent.Cast(GetOwner().GetRootParent().FindComponent(R3D_ParatroopDropComponent));
		return drop && drop.IsAirborne();
	}
}