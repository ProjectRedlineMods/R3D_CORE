//! The game master moves an aircraft: its pilot's machine jumps it there, which the server's movement check would refuse
modded class SCR_EditableVehicleComponent
{
	override bool SetTransform(vector transform[4], bool changedByUser = false)
	{
		if (IsServer() && GetOwner())
		{
			R3D_NwkPlaneMovementComponent movement = R3D_NwkPlaneMovementComponent.Cast(GetOwner().FindComponent(R3D_NwkPlaneMovementComponent));
			if (movement)
				movement.AllowJump(transform[3]);
		}
		return super.SetTransform(transform, changedByUser);
	}
}
