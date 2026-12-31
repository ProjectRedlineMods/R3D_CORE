//! Game Master (Arma Reforger): the editor refuses to place anything where the cursor is on something steep, such as the side
//! of a vehicle or a tree. For a flight point that is where one clicks: it goes on the ground below then.
modded class SCR_PreviewEntityEditorUIComponent
{
	override protected bool GetPreviewPosAboveGeometry(vector cameraPos, vector cursorDir, out vector worldPos, out EEditorTransformVertical verticalMode)
	{
		vector pos = worldPos;
		EEditorTransformVertical mode = verticalMode;
		if (super.GetPreviewPosAboveGeometry(cameraPos, cursorDir, pos, mode))
		{
			worldPos = pos;
			verticalMode = mode;
			return true;
		}
		if (!R3D_IsPlacingFlightPoint())
			return false;

		TraceParam trace = new TraceParam();
		trace.Start = cameraPos;
		trace.End = trace.Start + cursorDir;
		trace.LayerMask = EPhysicsLayerPresets.Projectile;
		trace.Flags = TraceFlags.ENTS | TraceFlags.WORLD;
		trace.ExcludeArray = m_PreviewEntityManager.GetExcludeArray();
		float hit = m_World.TraceMove(trace, null);
		if (hit >= 1)
			return false;
		worldPos = cameraPos + cursorDir * hit;
		worldPos[1] = m_World.GetSurfaceY(worldPos[0], worldPos[2]);
		verticalMode = EEditorTransformVertical.TERRAIN;
		return true;
	}

	protected bool R3D_IsPlacingFlightPoint()
	{
		if (!m_PlacingManager)
			return false;
		ResourceName prefab = m_PlacingManager.GetSelectedPrefab();
		if (prefab.IsEmpty())
			return false;
		Resource res = Resource.Load(prefab);
		if (!res || !res.IsValid())
			return false;
		IEntityComponentSource source = SCR_EditableEntityComponentClass.GetEditableEntitySource(res);
		return source && source.GetClassName().ToType() && source.GetClassName().ToType().IsInherited(R3D_EditableFlightPointComponent);
	}
}
