//------------------------------------------------------------------------------------------------
//! What a guided round homes on: a point in the world (and its velocity) that some entity keeps current, such as the
//! spot of an aircraft's laser designator. A round's R3D_GuidedMissileComponent holds the entity that carries one of
//! these (replicated by its RplId) and asks it for the point every frame, on every machine.
class R3D_GuidanceSourceComponentClass : ScriptGameComponentClass
{
}

class R3D_GuidanceSourceComponent : ScriptGameComponent
{
	//! EOnFrame on every machine: a plain ScriptComponent is not ticked on remote proxies (see R3D_AircraftFrameComponent)
	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}

	//! The point to home on now, world space, and its velocity; false while there is none (the round flies on unguided)
	bool GetGuidancePoint(out vector point, out vector velocity)
	{
		return false;
	}

	//! Server: a round that homes on this source was launched / is gone (detonated, deleted)
	void OnRoundLaunched(R3D_GuidedMissileComponent round);
	void OnRoundGone(R3D_GuidedMissileComponent round);

	//! The source component of an entity, if it has one
	static R3D_GuidanceSourceComponent Of(IEntity entity)
	{
		if (!entity)
			return null;
		return R3D_GuidanceSourceComponent.Cast(entity.FindComponent(R3D_GuidanceSourceComponent));
	}
}
