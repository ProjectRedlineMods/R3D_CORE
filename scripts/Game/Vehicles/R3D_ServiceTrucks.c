//! Arma Reforger: the fuel, repair and ammo trucks only work while they stand still, and the game wants a speed of
//! exactly zero. An aircraft that is being filled or loaded gets heavier, its physics wakes, and a truck parked beside
//! it then shivers by under 1 cm/s: the truck was refused again and again and refuelling took many times as long.
//! Anything slower than a crawl counts as standing still.
modded class SCR_BaseSupportStationComponent
{
	protected static const float R3D_STILL_SPEED = 0.05;	// m/s
	protected static const float R3D_STILL_TURN = 0.02;		// rad/s

	//------------------------------------------------------------------------------------------------
	override protected bool IsMoving()
	{
		if (!super.IsMoving())
			return false;

		// ambulances and the rest keep the game's own rule
		ESupportStationType type = GetSupportStationType();
		if (type != ESupportStationType.FUEL && type != ESupportStationType.REPAIR && type != ESupportStationType.VEHICLE_WEAPON && type != ESupportStationType.PYLON)
			return true;

		Physics physics = m_PhysicsVehicle.GetPhysics();
		return physics.GetVelocity().LengthSq() > R3D_STILL_SPEED * R3D_STILL_SPEED || physics.GetAngularVelocity().LengthSq() > R3D_STILL_TURN * R3D_STILL_TURN;
	}
}

//! A gun turret on an aircraft hands the game its own outline, so an ammo truck had to stand under the turret itself: out
//! of reach for a tail turret, which is filled at a point beside the fuselage. For a turret on one of our aircraft the
//! truck may stand anywhere beside the aircraft, as it may for the fuel and repair trucks.
modded class SCR_VehicleWeaponSupportStationComponent
{
	//------------------------------------------------------------------------------------------------
	override bool IsInRange(notnull IEntity actionOwner, vector actionPosition)
	{
		if (super.IsInRange(actionOwner, actionPosition))
			return true;

		IEntity aircraft = actionOwner.GetParent();
		if (!aircraft || !actionOwner.FindComponent(TurretControllerComponent) || !aircraft.FindComponent(ADM_FixedWingSimulation))
			return false;

		vector mins, maxs;
		aircraft.GetBounds(mins, maxs);
		return Math3D.IntersectionSphereAABB(aircraft.CoordToLocal(GetPosition()), GetRange(), mins, maxs);
	}
}

//! Aircraft carry many times the fuel of a helicopter. An aircraft prefab can have its tanks filled faster than the game's
//! own rate; every other vehicle keeps 1.
modded class SCR_RefuelAtSupportStationAction
{
	[Attribute("1", UIWidgets.EditBox, "How many times faster than the game's own rate this vehicle's tanks are filled", params: "0.1 20 0.1")]
	protected float m_fR3DFillSpeed;

	//------------------------------------------------------------------------------------------------
	override float GetActionProgressScript(float fProgress, float timeSlice)
	{
		return super.GetActionProgressScript(fProgress, timeSlice * m_fR3DFillSpeed);
	}

	//------------------------------------------------------------------------------------------------
	override protected bool LoopActionUpdate(float timeSlice)
	{
		return super.LoopActionUpdate(timeSlice * m_fR3DFillSpeed);
	}
}
