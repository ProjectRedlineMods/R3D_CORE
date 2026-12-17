[BaseContainerProps(), BaseContainerCustomStringTitleField("Prop blur entry")]
class R3D_PropBlurEntry
{
	[Attribute("1", UIWidgets.EditBox, "Engine index (ADM_EngineComponent m_EngIndex) that turns this propeller")]
	int m_iEngineIndex;

	[Attribute("", UIWidgets.EditBox, "SlotManagerComponent slot holding the propeller blades. Its entity needs a ParametricMaterialInstanceComponent and a material with AllowUserAlphaBias (plus a noise OpacityMap and AlphaTest for a dithered dissolve).")]
	string m_sPropSlot;

	[Attribute("", UIWidgets.EditBox, "SlotManagerComponent slot holding the blur disc. Its entity needs a ParametricMaterialInstanceComponent and a blur material with AllowUserAlphaBias.")]
	string m_sBlurSlot;

	[Attribute("", UIWidgets.ResourceNamePicker, "Propeller mesh with bent blades (ground strike), shown in place of the blades once the engine has failed (ADM_EngineComponent.IsFailed) or the propeller part is destroyed (with the aircraft, its hull destruction destroys every slotted part). Same skeleton and import settings as the normal mesh.", "xob")]
	ResourceName m_sStrikeModel;

	ADM_EngineComponent m_Engine;
	IEntity m_PropEnt;
	VObject m_NormalObject;
	ref Resource m_StrikeRes;
	bool m_bStruck;
	ParametricMaterialInstanceComponent m_PropMat;
	ParametricMaterialInstanceComponent m_BlurMat;
	int m_iPropParam = -1;
	int m_iBlurParam = -1;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Crossfades propeller blades into a blur disc as the engine RPM rises")]
class R3D_PropBlurComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Propeller blur for fixed-wing aircraft (the helicopter rotor blur swap is not available to them, and pops).
//! For each entry, the blur disc fades in over m_fBlurStartRPM..m_fBlurEndRPM and the blades dissolve over the
//! shorter, later band m_fBladeStartRPM..m_fBladeEndRPM, so the blur covers the dissolve,
//! using the material instance alpha test bias (SetUserAlphaTestParam, 0 = fully shown, 255 = hidden). Both run
//! from the engine's spooled RPM, so the crossfade follows engine spin-up and spin-down smoothly.
//! Visual only: runs on every machine from replicated engine state and does nothing on a dedicated server.
class R3D_PropBlurComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.Object, "One entry per propeller")]
	protected ref array<ref R3D_PropBlurEntry> m_aProps;

	[Attribute("180", UIWidgets.EditBox, "RPM where the blur disc starts to appear")]
	protected float m_fBlurStartRPM;

	[Attribute("320", UIWidgets.EditBox, "RPM where the blur disc is fully shown")]
	protected float m_fBlurEndRPM;

	[Attribute("220", UIWidgets.EditBox, "RPM where the blades start to dissolve. Keep this band short and late, so the blur already covers the dissolve.")]
	protected float m_fBladeStartRPM;

	[Attribute("300", UIWidgets.EditBox, "RPM where the blades are at their least visible")]
	protected float m_fBladeEndRPM;

	[Attribute("0", UIWidgets.Slider, "How much of the blades stays visible over the blur at full RPM (0 = blades fully dissolve)", "0 1 0.01")]
	protected float m_fBladeKeep;

	protected bool m_bReady;
	protected float m_fRefreshTimer;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !m_aProps || m_aProps.IsEmpty())
			return;

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! Slot entities are attached after OnPostInit, so look everything up on the first frames
	protected bool Resolve(IEntity owner)
	{
		SlotManagerComponent slots = SlotManagerComponent.Cast(owner.FindComponent(SlotManagerComponent));
		if (!slots)
			return false;

		array<Managed> found = {};
		owner.FindComponents(ADM_EngineComponent, found);

		bool all = true;
		foreach (R3D_PropBlurEntry e : m_aProps)
		{
			if (!e.m_Engine)
			{
				foreach (Managed m : found)
				{
					ADM_EngineComponent engine = ADM_EngineComponent.Cast(m);
					if (engine && engine.GetIndex() == e.m_iEngineIndex)
						e.m_Engine = engine;
				}
			}
			IEntity propEnt = SlotEntity(slots, e.m_sPropSlot);
			if (propEnt != e.m_PropEnt)
			{
				e.m_PropEnt = propEnt;
				e.m_bStruck = false;
				e.m_NormalObject = null;
				if (propEnt)
					e.m_NormalObject = propEnt.GetVObject();
			}
			ParametricMaterialInstanceComponent propMat = FindMaterial(slots, e.m_sPropSlot);
			if (propMat != e.m_PropMat)
				e.m_iPropParam = -1; // new instance: push the current value again
			e.m_PropMat = propMat;
			ParametricMaterialInstanceComponent blurMat = FindMaterial(slots, e.m_sBlurSlot);
			if (blurMat != e.m_BlurMat)
				e.m_iBlurParam = -1;
			e.m_BlurMat = blurMat;
			if (!e.m_Engine || !e.m_BlurMat)
				all = false;
		}
		return all;
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SlotEntity(SlotManagerComponent slots, string slotName)
	{
		if (slotName.IsEmpty())
			return null;
		EntitySlotInfo slot = slots.GetSlotByName(slotName);
		if (!slot)
			return null;
		return slot.GetAttachedEntity();
	}

	//------------------------------------------------------------------------------------------------
	protected ParametricMaterialInstanceComponent FindMaterial(SlotManagerComponent slots, string slotName)
	{
		IEntity ent = SlotEntity(slots, slotName);
		if (!ent)
			return null;
		return ParametricMaterialInstanceComponent.Cast(ent.FindComponent(ParametricMaterialInstanceComponent));
	}

	//------------------------------------------------------------------------------------------------
	//! Smoothstep of rpm across start..end, 0..1
	protected static float Band(float rpm, float start, float end)
	{
		float t = Math.Clamp((rpm - start) / Math.Max(end - start, 1), 0, 1);
		return t * t * (3 - 2 * t);
	}

	//! 0 = no blur, 1 = blur fully shown
	float GetBlurAmount(int entry)
	{
		if (!m_aProps.IsIndexValid(entry) || !m_aProps[entry].m_Engine || m_aProps[entry].m_bStruck)
			return 0;	// a broken propeller shows its bent blades, never a blur
		return Band(m_aProps[entry].m_Engine.GetRPM(), m_fBlurStartRPM, m_fBlurEndRPM);
	}

	//! 0 = blades fully shown, 1 = blades dissolved
	float GetBladeFade(int entry)
	{
		if (!m_aProps.IsIndexValid(entry) || !m_aProps[entry].m_Engine || m_aProps[entry].m_bStruck)
			return 0;
		return Band(m_aProps[entry].m_Engine.GetRPM(), m_fBladeStartRPM, m_fBladeEndRPM);
	}

	//------------------------------------------------------------------------------------------------
	//! True when the propeller part's own default hit zone is destroyed (the aircraft wreck destroys its slotted parts)
	protected static bool IsPartDestroyed(IEntity part)
	{
		SCR_DamageManagerComponent dm = SCR_DamageManagerComponent.GetDamageManager(part);
		return dm && dm.GetState() == EDamageState.DESTROYED;
	}

	//! Swaps the propeller to its bent mesh once its engine has failed or the propeller is destroyed, and back after a repair
	protected void UpdateStrike(R3D_PropBlurEntry e)
	{
		if (!e.m_PropEnt || !e.m_Engine || e.m_sStrikeModel.IsEmpty())
			return;
		bool struck = e.m_Engine.IsFailed() || IsPartDestroyed(e.m_PropEnt);
		if (struck == e.m_bStruck)
			return;

		VObject obj = e.m_NormalObject;
		if (struck)
		{
			if (!e.m_StrikeRes)
				e.m_StrikeRes = Resource.Load(e.m_sStrikeModel);
			if (!e.m_StrikeRes || !e.m_StrikeRes.IsValid())
				return;
			obj = e.m_StrikeRes.GetResource().ToVObject();
		}
		if (!obj)
			return;
		e.m_PropEnt.SetObject(obj, "");
		e.m_bStruck = struck;
		e.m_iPropParam = -1;	// push the blade alpha again to the new mesh
	}

	//! True while entry's propeller shows its bent (ground strike) mesh
	bool IsStruck(int entry)
	{
		return m_aProps.IsIndexValid(entry) && m_aProps[entry].m_bStruck;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		// keep resolving until every slot is attached; refresh now and then in case a prop is replaced or destroyed
		m_fRefreshTimer -= timeSlice;
		if (!m_bReady || m_fRefreshTimer <= 0)
		{
			m_bReady = Resolve(owner);
			m_fRefreshTimer = 2;
		}

		foreach (int i, R3D_PropBlurEntry e : m_aProps)
		{
			UpdateStrike(e);
			int propParam = Math.Round(GetBladeFade(i) * (1 - m_fBladeKeep) * 255);
			int blurParam = Math.Round((1 - GetBlurAmount(i)) * 255);
			if (!e.m_PropMat)
				blurParam = 255; // no blades (destroyed or detached): no blur either

			if (e.m_PropMat && propParam != e.m_iPropParam)
			{
				e.m_PropMat.SetUserAlphaTestParam(propParam);
				e.m_iPropParam = propParam;
			}
			if (e.m_BlurMat && blurParam != e.m_iBlurParam)
			{
				e.m_BlurMat.SetUserAlphaTestParam(blurParam);
				e.m_iBlurParam = blurParam;
			}
		}
	}
}
