class R3D_RadarCrossSectionComponentClass : ScriptComponentClass
{
}

class R3D_RadarCrossSectionComponent: ScriptComponent
{
	[Attribute(desc: "RCS ellipsoid extents in m^2")]
	vector RCS_area;
	
	static ref array<IEntity> lsRCS = {};
	
	// Return the effective radar cross section from a viewing position, in m^2
	float GetEffectiveRCSFrom(vector worldPos) {
		vector tform[4];
		vector contributions;
		
		GetOwner().GetWorldTransform(tform);
		
		vector direction = worldPos - tform[3];
		direction.Normalize();
		
		// Unsigned: an extent counts the same seen from either side. With signed dot products a view from the
		// negative side of an axis subtracted that extent and the result (and the SNR built on it) went negative.
		contributions[0] = Math.AbsFloat(vector.Dot(tform[0], direction));
		contributions[1] = Math.AbsFloat(vector.Dot(tform[1], direction));
		contributions[2] = Math.AbsFloat(vector.Dot(tform[2], direction));
		
		return vector.Dot(contributions, RCS_area);
	}
	
	// Return the effective speed towards a position in m/s. Positive is closing.
	float GetSpeedTowards(vector worldPos) {
		// an owner without physics does not move
		Physics physics = GetOwner().GetPhysics();
		if (!physics)
			return 0;

		vector velWorld = physics.GetVelocity();

		vector direction = worldPos - GetOwner().GetOrigin();
		direction.Normalize();
		
		return vector.Dot(direction, velWorld);
	}
	
	override event protected void EOnInit(IEntity owner) {
		if (Replication.IsServer()) {
			R3D_RadarCrossSectionComponent.lsRCS.Insert(owner);
		}
	}
}
