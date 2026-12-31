//! What an airdropped load shows of its parachute rigging
enum R3D_ECargoRig
{
	NONE,		// nothing (never rigged)
	PACKED,		// the packed parachute and the folded slings lie on the load
	FLYING,		// the canopy is out: its own slings run to the load's rings
	LANDED		// the canopy is gone: the slings lie slack over the load
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Parachute rigging of an airdrop load: where the canopy's slings are tied, and what is drawn before the drop and after the landing")]
class R3D_CargoRiggingComponentClass : ScriptComponentClass {}

//! On a load made for airdropping (a pallet, a vehicle platform): the four rings the canopy's slings end on, how high the
//! slings meet, and the models of the packed parachute and of the slack slings. The canopy reads it (R3D_ParachuteCloth).
//! A load without it gets its slings tied to the top corners of its own bounds.
class R3D_CargoRiggingComponent : ScriptComponent
{
	[Attribute("0.5 1.5 0.5", UIWidgets.EditBox, "The four rings: at plus and minus X, at height Y, at plus and minus Z about RingCentreZ (metres, the load's frame)", category: "Slings")]
	protected vector m_vRings;

	[Attribute("0", UIWidgets.EditBox, "Middle of the rings along the load, m", category: "Slings")]
	protected float m_fRingCentreZ;

	[Attribute("3.7", UIWidgets.EditBox, "Height of the point where the slings meet, above the load's origin, m", category: "Slings")]
	protected float m_fLinkHeight;

	[Attribute("", UIWidgets.ResourceNamePicker, "Model drawn until the canopy opens: the packed parachute and the folded slings (same origin as the load)", "xob", category: "Models")]
	protected ResourceName m_sPackedModel;

	[Attribute("", UIWidgets.ResourceNamePicker, "Model drawn after the landing: the slack slings (same origin as the load)", "xob", category: "Models")]
	protected ResourceName m_sLandedModel;

	[RplProp(onRplName: "ShowRig")]
	protected R3D_ECargoRig m_eRig = R3D_ECargoRig.PACKED;

	protected IEntity m_Drawn;			// this machine's own entity with the model of the present state
	protected ResourceName m_sDrawn;

	static R3D_CargoRiggingComponent Find(IEntity load)
	{
		if (!load)
			return null;
		return R3D_CargoRiggingComponent.Cast(load.FindComponent(R3D_CargoRiggingComponent));
	}

	//! Where the slings of any load are tied (four points, the load's frame) and where they meet
	static void GetTies(notnull IEntity load, notnull array<vector> ties, out vector link)
	{
		vector half;
		vector centre;
		R3D_CargoRiggingComponent rig = Find(load);
		if (rig)
		{
			half = Vector(rig.m_vRings[0], 0, rig.m_vRings[2]);
			centre = Vector(0, rig.m_vRings[1], rig.m_fRingCentreZ);
			link = Vector(0, rig.m_fLinkHeight, rig.m_fRingCentreZ);
		}
		else
		{
			vector mins, maxs;
			load.GetBounds(mins, maxs);
			half = Vector((maxs[0] - mins[0]) * 0.47, 0, (maxs[2] - mins[2]) * 0.47);
			centre = Vector((maxs[0] + mins[0]) * 0.5, maxs[1] - 0.05, (maxs[2] + mins[2]) * 0.5);
			link = centre + vector.Up * Math.Max(1.5, Math.Max(half[0], half[2]) * 1.6);
		}
		ties.Clear();
		ties.Insert(centre + Vector(-half[0], 0, -half[2]));
		ties.Insert(centre + Vector(half[0], 0, -half[2]));
		ties.Insert(centre + Vector(-half[0], 0, half[2]));
		ties.Insert(centre + Vector(half[0], 0, half[2]));
	}

	R3D_ECargoRig GetRig()
	{
		return m_eRig;
	}

	//! Server: the canopy tells what has become of the rigging
	void SetRig(R3D_ECargoRig rig)
	{
		if (!Replication.IsServer() || rig == m_eRig)
			return;
		m_eRig = rig;
		Replication.BumpMe();
		ShowRig();
	}

	//! Every machine that draws
	protected void ShowRig()
	{
		if (System.IsConsoleApp() || !GetOwner())
			return;
		ResourceName model;
		if (m_eRig == R3D_ECargoRig.PACKED)
			model = m_sPackedModel;
		else if (m_eRig == R3D_ECargoRig.LANDED)
			model = m_sLandedModel;
		if (model == m_sDrawn && (m_Drawn || model.IsEmpty()))
			return;
		SCR_EntityHelper.DeleteEntityAndChildren(m_Drawn);
		m_Drawn = R3D_LocalModel.Attach(GetOwner(), model);
		m_sDrawn = model;
	}

	override void EOnInit(IEntity owner)
	{
		ShowRig();
	}

	override void OnPostInit(IEntity owner)
	{
		SetEventMask(owner, EntityEvent.INIT);
	}

	override void OnDelete(IEntity owner)
	{
		SCR_EntityHelper.DeleteEntityAndChildren(m_Drawn);
		super.OnDelete(owner);
	}
}

//! A model on an entity, on this machine only
class R3D_LocalModel
{
	//! At the parent's origin, moving with it; null without a model
	static IEntity Attach(notnull IEntity parent, ResourceName model)
	{
		if (model.IsEmpty())
			return null;
		Resource res = Resource.Load(model);
		if (!res || !res.IsValid())
		{
			Print("R3D_LocalModel: cannot load " + model, LogLevel.ERROR);
			return null;
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.LOCAL;
		sp.Parent = parent;
		// a bare entity cannot hang on another one: it takes the Hierarchy of this prefab
		IEntity e = GetGame().SpawnEntityPrefabLocal(Resource.Load(R3D_EjectedSeat.MODEL_HOLDER), parent.GetWorld(), sp);
		if (!e)
			return null;
		e.SetObject(res.GetResource().ToVObject(), "");
		e.SetFlags(EntityFlags.VISIBLE, true);
		return e;
	}
}
