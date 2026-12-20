[ComponentEditorProps(category: "R3D/Aircraft", description: "Weight of a rack, pod or gun on an aircraft's hardpoint: its own, and that of the ammunition in its gun")]
class R3D_StoreWeightComponentClass : ScriptComponentClass
{
}

//! Weight of a hardpoint item whose entity has no physics mass of its own (rack, rocket pod, gun).
//! R3D_AircraftMassComponent adds it to the aircraft's payload when it counts stores (m_bCountStores). Bombs and rockets
//! on the rack or in the pod weigh their own physics mass and are not part of this.
//! The round count is replicated by the weapon itself, so every machine works out the same weight.
class R3D_StoreWeightComponent : ScriptComponent
{
	[Attribute("0", UIWidgets.EditBox, "Weight of the item without ammunition, kg", params: "0 inf")]
	protected float m_fEmptyKg;

	[Attribute("0", UIWidgets.EditBox, "Weight of one round of its gun, kg. Leave at 0 on bomb racks and rocket pods: their rounds weigh themselves", params: "0 inf")]
	protected float m_fKgPerRound;

	//------------------------------------------------------------------------------------------------
	//! Weight now, kg
	float GetWeight()
	{
		if (m_fKgPerRound <= 0)
			return m_fEmptyKg;
		BaseMuzzleComponent muzzle = BaseMuzzleComponent.Cast(GetOwner().FindComponent(BaseMuzzleComponent));
		if (!muzzle)
		{
			// weapons built on Cannon_base keep the muzzle inside their weapon component
			BaseWeaponComponent weapon = BaseWeaponComponent.Cast(GetOwner().FindComponent(BaseWeaponComponent));
			if (weapon)
				muzzle = weapon.GetCurrentMuzzle();
		}
		if (!muzzle)
			return m_fEmptyKg;
		return m_fEmptyKg + Math.Max(muzzle.GetAmmoCount(), 0) * m_fKgPerRound;
	}
}
