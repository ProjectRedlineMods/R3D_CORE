[ComponentEditorProps(category: "R3D/Aircraft", description: "An airdrop platform's vehicle: lashed on in its R3D_LoadableCargoSlot, the same on every machine")]
class R3D_PlatformCargoComponentClass : R3D_AircraftCargoComponentClass {}

//! A platform a vehicle is lashed on, for airdropping it. The platform is the body that is loaded into the aircraft
//! (R3D_LoadableCargoComponent), dropped (R3D_CargoRiggingComponent) and lands; the vehicle rides in its slot until it is
//! released (R3D_PlatformVehicleAction) and drives off. The lashings run from the deck to the vehicle's own wheel hubs.
class R3D_PlatformCargoComponent : R3D_AircraftCargoComponent
{
	[Attribute("4.9", UIWidgets.EditBox, "Longest vehicle, m (its bounds)", category: "Vehicle")]
	protected float m_fMaxLength;

	[Attribute("1.25", UIWidgets.EditBox, "Widest axle, from the middle to the centre of a wheel, m", category: "Vehicle")]
	protected float m_fMaxTrack;

	[Attribute("550", UIWidgets.EditBox, "The platform's own mass, kg: the vehicle's is added", category: "Vehicle")]
	protected float m_fOwnMass;

	[Attribute("", UIWidgets.ResourceNamePicker, "Prefab of the eight lashings (bones deck_0..7 and load_0..7: 0..3 on the left, rear to front, 4..7 on the right)", "et", category: "Lashings")]
	protected ResourceName m_sLashing;

	[Attribute("", UIWidgets.ResourceNamePicker, "Low cushion between deck and frame", "xob", category: "Lashings")]
	protected ResourceName m_sCushionLow;

	[Attribute("", UIWidgets.ResourceNamePicker, "High cushion, for a vehicle with room for it", "xob", category: "Lashings")]
	protected ResourceName m_sCushionHigh;

	[Attribute("0.36", UIWidgets.EditBox, "Height of the high cushion, m", category: "Lashings")]
	protected float m_fCushionHigh;

	[Attribute("0.12", UIWidgets.EditBox, "Height of the deck, m", category: "Lashings")]
	protected float m_fDeck;

	[Attribute("1.2 0.13 2.6", UIWidgets.EditBox, "Deck rings: how far out, how high, and how far fore and aft the outermost may lie from the vehicle's middle, m", category: "Lashings")]
	protected vector m_vDeckRing;

	protected IEntity m_Lashing;		// this machine's own models
	protected IEntity m_Cushion;
	protected IEntity m_Drawn;			// the vehicle they were made for
	protected ref array<int> m_aBones;
	protected ref array<vector> m_aMoves;	// for each: how far it is from its rest position

	// the rest positions of the lashing model's bones, along the vehicle
	static const ref array<float> DECK_REST = {-2.2, -0.9, 0.9, 2.2};
	static const ref array<float> LOAD_REST = {-1.45, -1.05, 1.05, 1.45};
	static const float DECK_REST_X = 1.2;
	static const float LOAD_REST_X = 0.62;
	static const float DECK_REST_Y = 0.13;
	static const float LOAD_REST_Y = 0.42;

	//! The platforms a bare vehicle is put on when it is airdropped: the first it fits
	static const ref array<ResourceName> PLATFORMS = {
		"{6E3D0A51C7B20020}Prefabs/R3D_Parachutes/R3D_AirdropPlatform_20.et",
		"{6E3D0A51C7B20028}Prefabs/R3D_Parachutes/R3D_AirdropPlatform_28.et"
	};

	//! The platform component of an entity, or null (never the aircraft it stands in)
	static R3D_PlatformCargoComponent On(IEntity platform)
	{
		if (!platform)
			return null;
		return R3D_PlatformCargoComponent.Cast(platform.FindComponent(R3D_PlatformCargoComponent));
	}

	//------------------------------------------------------------------------------------------------
	//! Wheel centres of a vehicle in its own frame: rear left, front left, rear right, front right. False without wheels.
	static bool GetWheels(notnull IEntity vehicle, notnull array<vector> wheels)
	{
		wheels.Clear();
		Animation anim = vehicle.GetAnimation();
		if (!anim)
			return false;
		array<string> sides = {"L", "R"};
		foreach (string side : sides)
		{
			vector front, rear;
			bool any;
			for (int i = 1; i <= 5; i++)
			{
				int bone = anim.GetBoneIndex("v_wheel_" + side + "0" + i.ToString());
				if (bone == -1)
					continue;
				vector m[4];
				anim.GetBoneMatrix(bone, m);
				if (!any || m[3][2] > front[2])
					front = m[3];
				if (!any || m[3][2] < rear[2])
					rear = m[3];
				any = true;
			}
			if (!any)
				return false;
			wheels.Insert(rear);
			wheels.Insert(front);
		}
		return true;
	}

	//! Why this vehicle does not go on here ("" when it does)
	string WhyNot(IEntity vehicle)
	{
		if (!vehicle)
			return "#R3D-UI_NoVehicleNearby";
		if (GetCargo())
			return "#R3D-UI_PlatformTaken";
		array<vector> wheels = {};
		if (!GetWheels(vehicle, wheels))
			return "#R3D-UI_DoesNotFitPlatform";
		vector mins, maxs;
		vehicle.GetBounds(mins, maxs);
		if (maxs[2] - mins[2] > m_fMaxLength)
			return "#R3D-UI_DoesNotFitPlatform";
		foreach (vector w : wheels)
		{
			if (Math.AbsFloat(w[0]) > m_fMaxTrack)
				return "#R3D-UI_DoesNotFitPlatform";
		}
		return WhyNotLoadable(vehicle);
	}

	//! It can be lashed on or released here: standing on the ground or lying still, not in an aircraft
	bool IsStanding()
	{
		IEntity owner = GetOwner();
		if (owner.GetParent())
			return false;
		Physics ph = owner.GetPhysics();
		if (ph && ph.GetVelocity().Length() > 0.5)
			return false;
		R3D_CargoRiggingComponent rig = R3D_CargoRiggingComponent.Find(owner);
		return !rig || rig.GetRig() != R3D_ECargoRig.FLYING;
	}

	//! Server: lash the vehicle on
	bool PutOn(IEntity vehicle)
	{
		if (!Replication.IsServer() || !WhyNot(vehicle).IsEmpty())
			return false;
		return SetCargo(vehicle);
	}

	//! Server: the vehicle is free, standing on the deck
	IEntity LetGo()
	{
		if (!Replication.IsServer() || !GetSlot() || !GetCargo())
			return null;
		vector mat[4];
		GetCargo().GetWorldTransform(mat);
		IEntity vehicle = ReleaseCargo();
		if (!vehicle)
			return null;
		mat[3] = mat[3] + mat[1] * 0.03;
		vehicle.SetWorldTransform(mat);
		vehicle.Update();
		Physics ph = vehicle.GetPhysics();
		if (ph)
		{
			ph.SetActive(ActiveState.ACTIVE);
			ph.SetVelocity(vector.Zero);
			ph.SetAngularVelocity(vector.Zero);
		}
		return vehicle;
	}

	//! Server: a bare vehicle that leaves an aircraft gets a platform under it. Returns what is to be dropped: the platform,
	//! or the vehicle itself when it fits on none.
	static IEntity Under(notnull IEntity vehicle)
	{
		if (!Replication.IsServer() || !vehicle.Type().IsInherited(BaseVehicle))
			return vehicle;
		foreach (ResourceName prefab : PLATFORMS)
		{
			Resource res = Resource.Load(prefab);
			if (!res || !res.IsValid())
				continue;
			EntitySpawnParams sp = new EntitySpawnParams();
			sp.TransformMode = ETransformMode.WORLD;
			vehicle.GetWorldTransform(sp.Transform);
			IEntity platform = GetGame().SpawnEntityPrefab(res, vehicle.GetWorld(), sp);
			R3D_PlatformCargoComponent on = On(platform);
			if (on && on.PutOn(vehicle))
				return platform;
			SCR_EntityHelper.DeleteEntityAndChildren(platform);
		}
		Print("R3D_PlatformCargoComponent: no platform fits " + vehicle, LogLevel.WARNING);
		return vehicle;
	}

	//------------------------------------------------------------------------------------------------
	override protected void CargoChanged()
	{
		IEntity vehicle = GetCargo();
		Physics ph = GetOwner().GetPhysics();
		if (ph)
		{
			float mass = m_fOwnMass;
			if (vehicle && vehicle.GetPhysics())
				mass += vehicle.GetPhysics().GetMass();
			ph.SetMass(mass);
		}
		if (vehicle != m_Drawn || (!vehicle && (m_Lashing || m_Cushion)))	// (a deleted one leaves m_Drawn empty)
			Draw(vehicle);
	}

	//! Every machine that draws: lashings and cushions for this vehicle (null: none)
	protected void Draw(IEntity vehicle)
	{
		m_Drawn = vehicle;
		SCR_EntityHelper.DeleteEntityAndChildren(m_Lashing);
		SCR_EntityHelper.DeleteEntityAndChildren(m_Cushion);
		ClearEventMask(GetOwner(), EntityEvent.FRAME);
		array<vector> wheels = {};
		if (!vehicle || System.IsConsoleApp() || !GetWheels(vehicle, wheels))
			return;
		vector local[4];
		vehicle.GetLocalTransform(local);
		vector mins, maxs;
		vehicle.GetBounds(mins, maxs);
		vector at = Vector(0, 0, local[3][2]);
		// between the axles, under the frame
		ResourceName cushion = m_sCushionLow;
		if (mins[1] > m_fCushionHigh - 0.05)
			cushion = m_sCushionHigh;
		m_Cushion = R3D_LocalModel.Attach(GetOwner(), cushion);
		if (m_Cushion)
		{
			Math3D.MatrixIdentity4(local);
			local[3] = Vector(0, m_fDeck, at[2] + (wheels[0][2] + wheels[1][2]) * 0.5);
			m_Cushion.SetLocalTransform(local);
			m_Cushion.Update();
		}
		Resource res = Resource.Load(m_sLashing);
		if (!res || !res.IsValid())
			return;
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.LOCAL;
		sp.Parent = GetOwner();
		sp.Transform[3] = at;
		m_Lashing = GetGame().SpawnEntityPrefabLocal(res, GetOwner().GetWorld(), sp);
		if (!m_Lashing || !m_Lashing.GetAnimation())
			return;
		Animation anim = m_Lashing.GetAnimation();
		m_aBones = {};
		m_aMoves = {};
		for (int i = 0; i < 8; i++)
		{
			int side = i / 4;		// 0 left, 1 right
			int k = i - side * 4;	// rear to front
			int axle = k / 2;		// 0 rear, 1 front
			vector hub = wheels[side * 2 + axle];
			float sign = side * 2 - 1;
			// two to each hub, one from ahead of it and one from behind
			float along = hub[2] - 0.75;
			if (k == 1 || k == 3)
				along = hub[2] + 0.75;
			along = Math.Clamp(along, -m_vDeckRing[2], m_vDeckRing[2]);
			vector deck = Vector(sign * m_vDeckRing[0], m_vDeckRing[1], along);
			vector load = Vector(hub[0] + sign * 0.09, m_fDeck + hub[1], hub[2]);
			m_aBones.Insert(anim.GetBoneIndex("deck_" + i.ToString()));
			m_aMoves.Insert(deck - Vector(sign * DECK_REST_X, DECK_REST_Y, DECK_REST[k]));
			m_aBones.Insert(anim.GetBoneIndex("load_" + i.ToString()));
			m_aMoves.Insert(load - Vector(sign * LOAD_REST_X, LOAD_REST_Y, LOAD_REST[k]));
		}
		SetEventMask(GetOwner(), EntityEvent.FRAME);
		m_fPoseUntil = GetOwner().GetWorld().GetWorldTime() + 2000;
	}
	protected float m_fPoseUntil;

	//! The bones are set for a while, not once: a pose given while the model is still being set up is lost
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (m_Lashing && m_aBones)
		{
			Animation anim = m_Lashing.GetAnimation();
			vector mat[4];
			Math3D.MatrixIdentity4(mat);
			foreach (int i, int bone : m_aBones)
			{
				if (bone == -1)
					continue;
				mat[3] = m_aMoves[i];
				anim.SetBoneMatrix(m_Lashing, bone, mat);
			}
			m_Lashing.Update();
		}
		if (owner.GetWorld().GetWorldTime() > m_fPoseUntil)
			ClearEventMask(owner, EntityEvent.FRAME);
	}

	override void OnDelete(IEntity owner)
	{
		SCR_EntityHelper.DeleteEntityAndChildren(m_Lashing);
		SCR_EntityHelper.DeleteEntityAndChildren(m_Cushion);
		super.OnDelete(owner);
	}
}

//------------------------------------------------------------------------------------------------
//! On a platform: lash the nearest vehicle that fits on it, or release the one that is on it
class R3D_PlatformVehicleAction : ScriptedUserAction
{
	[Attribute("7", UIWidgets.EditBox, "Vehicles within this distance of the platform can be put on it, m")]
	protected float m_fReach;

	protected R3D_PlatformCargoComponent m_Platform;
	protected IEntity m_Nearest;
	protected float m_fNearest;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Platform = R3D_PlatformCargoComponent.On(pOwnerEntity);
	}

	protected bool Look(IEntity e)
	{
		if (e.GetParent() || !e.Type().IsInherited(BaseVehicle) || e.FindComponent(ADM_AirplaneControllerComponent))
			return true;
		float d = vector.DistanceXZ(e.GetOrigin(), GetOwner().GetOrigin());
		if (!m_Platform.WhyNot(e).IsEmpty())
			d += m_fReach * 2;	// only when there is no other: it tells the player why not
		if (d < m_fNearest)
		{
			m_fNearest = d;
			m_Nearest = e;
		}
		return true;
	}

	protected IEntity FindVehicle()
	{
		m_Nearest = null;
		m_fNearest = float.MAX;
		GetGame().GetWorld().QueryEntitiesBySphere(GetOwner().GetOrigin(), m_fReach, Look);
		return m_Nearest;
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Platform && m_Platform.IsStanding() && (m_Platform.GetCargo() || FindVehicle());
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Platform)
			return false;
		string why;
		if (m_Platform.GetCargo())
			why = R3D_AircraftCargoComponent.WhyNotLoadable(m_Platform.GetCargo());
		else
			why = m_Platform.WhyNot(FindVehicle());
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_Platform)
			return false;
		outName = "#R3D-UI_LashVehicle";
		if (m_Platform.GetCargo())
			outName = "#R3D-UI_ReleaseVehicle";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Platform || !m_Platform.IsStanding())
			return;
		if (m_Platform.GetCargo())
		{
			if (R3D_AircraftCargoComponent.WhyNotLoadable(m_Platform.GetCargo()).IsEmpty())
				m_Platform.LetGo();
		}
		else
			m_Platform.PutOn(FindVehicle());
	}
}
