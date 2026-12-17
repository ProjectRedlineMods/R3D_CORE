//! Stand up from a cargo seat and stay in the vehicle: unlike Get Out, which leaves through a door, this puts the
//! character on his feet on the floor in front of his seat (a step along the way he faces, on the cargo floor found by a
//! trace), upright in the vehicle's frame, so he can walk around the cargo bay. Put it in a seat slot's AdditionalActions
//! with the seat's context, like the slot's Get Out.
class R3D_StandUpAction : SCR_CompartmentUserAction
{
	[Attribute("0.6", UIWidgets.EditBox, "How far in front of the seated character he stands up, metres (along the way he faces)")]
	protected float m_fStepForward;

	[Attribute("1", UIWidgets.EditBox, "Highest the floor may be above the seated character's origin, metres (trace start)")]
	protected float m_fFloorSearchUp;

	[Attribute("1.5", UIWidgets.EditBox, "Lowest the floor may be below the seated character's origin, metres (trace end)")]
	protected float m_fFloorSearchDown;

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!character)
			return;

		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access || !access.IsInCompartment())
			return;

		vector mat[4];
		if (!StandTransform(character, mat))
			return;

		if (!access.GetOutVehicle_NoDoor(mat, false, false))
			return;

		super.PerformAction(pOwnerEntity, pUserEntity);
	}

	//------------------------------------------------------------------------------------------------
	//! Where the character stands: a step in front of him, on the floor below that point, upright in the vehicle's frame
	//! and facing the way he faced in the seat (levelled in the vehicle's frame)
	protected bool StandTransform(ChimeraCharacter character, out vector mat[4])
	{
		IEntity vehicle = GetOwner().GetRootParent();
		if (!vehicle)
			return false;

		vector seat[4];
		character.GetWorldTransform(seat);
		vector up = vehicle.GetTransformAxis(1);
		vector fwd = seat[2] - up * vector.Dot(seat[2], up);
		if (fwd.LengthSq() < 0.0001)
			fwd = vehicle.GetTransformAxis(2);
		fwd.Normalize();

		vector pos = seat[3] + fwd * m_fStepForward;
		TraceParam tr = new TraceParam();
		tr.Start = pos + up * m_fFloorSearchUp;
		tr.End = pos - up * m_fFloorSearchDown;
		tr.Flags = TraceFlags.ENTS | TraceFlags.WORLD;
		tr.LayerMask = EPhysicsLayerDefs.VehicleSimple | EPhysicsLayerDefs.VehicleComplex;
		tr.Exclude = character;
		float frac = character.GetWorld().TraceMove(tr, null);
		if (frac < 1)
			pos = tr.Start + (tr.End - tr.Start) * frac;

		mat[1] = up;
		mat[2] = fwd;
		mat[0] = (up * fwd).Normalized();
		mat[3] = pos;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!character)
			return false;

		CharacterControllerComponent controller = character.GetCharacterController();
		if (controller && controller.IsUnconscious())
			return false;

		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access || !access.IsInCompartment() || access.IsGettingIn() || access.IsGettingOut())
			return false;

		BaseCompartmentSlot compartment = access.GetCompartment();
		return compartment && compartment == GetCompartmentSlot();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		return CanBePerformed(user);
	}
}
