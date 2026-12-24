//! Game Master: check box in the properties of an entity with a radar (R3D_RadarComponent), switches it on or off.
//! Listed in Prefabs/Editor/Modes/EditorModeEdit.et.
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class R3D_RadarOnEditorAttribute : SCR_BaseEditorAttribute
{
	protected R3D_RadarComponent GetRadar(Managed item)
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(item);
		if (!editable || !editable.GetOwner())
			return null;
		return R3D_RadarComponent.Cast(editable.GetOwner().FindComponent(R3D_RadarComponent));
	}

	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		R3D_RadarComponent radar = GetRadar(item);
		if (!radar || radar.IsDestroyed())
			return null;
		return SCR_BaseEditorAttributeVar.CreateBool(radar.IsOn());
	}

	//! On the server
	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		R3D_RadarComponent radar = GetRadar(item);
		if (radar && var)
			radar.SetOn(var.GetBool());
	}
}
