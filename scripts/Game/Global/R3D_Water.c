//! Where the water is: the sea, lakes and rivers (Arma Reforger)
class R3D_Water
{
	//------------------------------------------------------------------------------------------------
	//! World height of the water at this place, however high the point is. A lookup takes about 0.6 microseconds.
	//! \return false where there is no water: no sea on this map, and no lake or river here
	static bool GetSurface(notnull BaseWorld world, vector at, out float height)
	{
		bool found = world.IsOcean();
		if (found)
			height = world.GetOceanHeight(at[0], at[2]);
		else
			height = -10000;

		// the engine only answers for a point under water, so it is asked just above the bottom
		float ground = world.GetSurfaceY(at[0], at[2]);
		vector water, waterMat[4], extents;
		EWaterSurfaceType waterType;
		if (!ChimeraWorldUtils.TryGetWaterSurface(world, Vector(at[0], ground + 0.1, at[2]), water, waterType, waterMat, extents))
			return found;
		height = Math.Max(height, water[1]);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! World height of what is below this place: the ground, or the water where that is higher
	static float GetGroundOrWater(notnull BaseWorld world, vector at)
	{
		float ground = world.GetSurfaceY(at[0], at[2]);
		float water;
		if (GetSurface(world, at, water))
			return Math.Max(ground, water);
		return ground;
	}
}
