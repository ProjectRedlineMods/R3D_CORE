//! The game master moves an aircraft: its pilot's machine jumps it there, which the server's movement check would refuse
modded class SCR_EditableVehicleComponent
{
	override bool SetTransform(vector transform[4], bool changedByUser = false)
	{
		// the base class may move the place (up to the ground) or refuse it, so it goes first
		if (!super.SetTransform(transform, changedByUser))
			return false;
		if (GetOwner())
		{
			R3D_NwkPlaneMovementComponent movement = R3D_NwkPlaneMovementComponent.Cast(GetOwner().FindComponent(R3D_NwkPlaneMovementComponent));
			if (movement)
				movement.AllowJump(transform[3]);
		}
		return true;
	}
}
