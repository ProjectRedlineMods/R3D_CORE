[ComponentEditorProps(category: "R3D/Rain", description: "Material inputs of one rain overlay layer (read by the R3D rain materials through Refs)")]
class R3D_RainLayerComponentClass : ScriptComponentClass
{
}

//! Sits on each local rain overlay entity spawned by R3D_WindshieldRainComponent. The R3D rain materials
//! (Assets/Rain/*.emat) read these fields every frame through their Refs blocks: AlphaMul, and the TCModShift U/V
//! that slides the drop textures (flow-back). Drop density is the entity's ParametricMaterialInstanceComponent
//! alpha test bias. Holds no logic: the aircraft component writes the fields.
class R3D_RainLayerComponent : ScriptComponent
{
	float m_fAlphaMul = 1;
	float m_fShiftU;
	float m_fShiftV;
}
