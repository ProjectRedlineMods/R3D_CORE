class R3D_ParachuteClothClass : R3D_ParachuteStateClass
{
}

//! How the canopy looks: opening, breathing in the wind, following its load, and lying down after the landing
class R3D_ParachuteCloth : R3D_ParachuteState
{
	[Attribute("2.5", UIWidgets.EditBox, "Seconds the canopy takes to fall over and collapse after landing (0: it stays as it is)", category: "Landing")]
	protected float m_fCollapseTime;

	[Attribute("80", UIWidgets.EditBox, "Degrees the canopy tips over downwind as it collapses", category: "Landing")]
	protected float m_fCollapseTilt;

	[Attribute("0.6", UIWidgets.EditBox, "Size of the collapsed canopy against the open one (it crumples toward the load)", category: "Landing")]
	protected float m_fCollapseScale;

	[Attribute("0.3", UIWidgets.EditBox, "Height of the collapsed canopy against the tipped-over one (the air goes out: it lies flat on the ground)", category: "Landing")]
	protected float m_fCollapseFlatten;

	[Attribute("", UIWidgets.EditBox, "Root bone of the canopy's rig, tipped over to collapse it; empty: the whole canopy entity is tipped (a canopy without a rig)", category: "Landing")]
	protected string m_sCollapseBone;

	[Attribute("0 0 0", UIWidgets.EditBox, "Point the canopy tips over about, local to the canopy entity (its height measured from the ground below the canopy's origin)", category: "Landing")]
	protected vector m_vCollapsePivot;

	[Attribute("1.2", UIWidgets.EditBox, "How fast (1/s) the canopy with its jumper or cargo turns to hang against the airflow, overhead in still air (0: left to the drag's own torque, which swings it about the centre of mass)", category: "Canopy")]
	protected float m_fAlignRate;

	[Attribute("35", UIWidgets.EditBox, "Most the canopy with its jumper or cargo leans from overhead, degrees (it trails back while the aircraft's speed bleeds off)", category: "Canopy")]
	protected float m_fMaxTilt;

	[Attribute("8", UIWidgets.EditBox, "Animated canopy: wind speed (m/s) at which the billow is at its liveliest (the graph's Wind variable goes 0..1)", category: "Animation")]
	protected float m_fGustWind;

	[Attribute("0", UIWidgets.EditBox, "Animated canopy: height of the canopy's origin above the ground that the collapse animation was made for, m (the canopy is lowered by the difference as it collapses)", category: "Animation")]
	protected float m_fCollapseGround;

	[Attribute("1.5", UIWidgets.EditBox, "Cargo canopy with slings on bones sling_0..3: height of the point where they meet above the canopy's origin, in the model, m", category: "Slings")]
	protected float m_fLinkHeight;

	[Attribute("0.85 0.035 0.85", UIWidgets.EditBox, "Cargo canopy: where the lower ends of the slings rest in the model, at plus and minus X and Z (sling_0 +X +Z, 1 -X +Z, 2 -X -Z, 3 +X -Z)", category: "Slings")]
	protected vector m_vSlingRest;

	[Attribute("", UIWidgets.ResourceNamePicker, "Drawn once more for every further canopy of a cluster: a prefab with this canopy's model and animation and nothing else, never replicated. Empty: one canopy is drawn whatever the load", "et", category: "Cluster")]
	protected ResourceName m_sClusterCanopy;

	[Attribute("6", UIWidgets.EditBox, "Most canopies drawn in a cluster (the drag still counts them all)", category: "Cluster")]
	protected int m_iClusterMost;

	[Attribute("15", UIWidgets.EditBox, "Half the angle between two neighbours in a cluster, seen from where the slings meet, degrees", category: "Cluster")]
	protected float m_fClusterSpread;
	protected float m_fCollapseStart = -1;		// world time, s, on this machine
	protected bool m_bCollapsed;
	protected vector m_vCollapseDir;			// downwind, level, local to the canopy
	protected int m_iCollapseBone = -1;
	protected vector m_aCollapseRest[4];		// the bone's rest pose in the model, or the canopy's local transform
	protected vector m_vPivotHere;				// the pivot on this machine (a jumper's: on the ground where they landed)

	// Animated canopy (a rig with the Open / Wind / Collapse graph variables): each machine drives its own copy
	static const string ANIM_VAR_OPEN = "Open";			// 0 packed .. 1 full: scrubs the opening clip
	static const string ANIM_VAR_WIND = "Wind";			// 0 calm .. 1 gusty: blends the two billow loops
	static const string ANIM_VAR_COLLAPSE = "Collapse";	// 0 flying .. 1 on the ground: scrubs the collapse clip
	protected AnimationControllerComponent m_AnimCtrl;
	protected int m_iVarOpen = -1;
	protected int m_iVarWind = -1;
	protected int m_iVarCollapse = -1;
	protected float m_fAnimOpenedAt = -1;		// world time, s, on this machine
	protected int m_iAnimBindTries;
	protected bool m_bArrivedOpen;				// it was already open / already down when it reached this machine
	protected bool m_bArrivedDown;
	protected float m_fCollapseAskedAt = -1;	// landed while the graph was not ready yet, s
	protected bool m_bAnimOpenSettled;			// it reached this machine already open: shown full, no opening played
	protected float m_fAnimWind;
	protected vector m_vAnimLastPos;
	protected bool m_bAnimLastPosSet;
	protected vector m_vCollapseUp;				// world: the ground's normal where the canopy comes to lie
	protected vector m_vCollapseToZ;			// world: where the canopy's Z points once it has turned for the collapse
	protected float m_fShownOpen = -1;			// last values given to the graph
	protected float m_fShownWind = -1;
	protected float m_fShownCollapse = -1;
	protected float m_fCollapseDrop;			// m the canopy is lowered so the cloth lies on the ground here

	//! Packed, the canopy is not drawn, and its collider (the size of the open canopy) touches nothing: it would hit
	//! the aircraft's hull and tail at the door
	override protected void ShowCanopy(bool show)
	{
		// the jumper (and an ejection seat's launch trail) hangs on this entity and is in plain view, and a hidden entity
		// hides them too, so only the cloth is put away
		if (m_fLaunchTime > 0 || m_bJumper)
		{
			m_bClothAway = !show;
			// a canopy without a rig cannot put its cloth away: hidden whole, like a jumper's
			if (ScaleCloth(show) || show)
				GetOwner().SetFlags(EntityFlags.VISIBLE, false);
			else
				GetOwner().ClearFlags(EntityFlags.VISIBLE, false);
		}
		else if (show)
			GetOwner().SetFlags(EntityFlags.VISIBLE, false);
		else
			GetOwner().ClearFlags(EntityFlags.VISIBLE, false);
		SetPackedCollision(!show);
		R3D_CargoRiggingComponent rig = CargoRig();
		if (rig && show)
			rig.SetRig(R3D_ECargoRig.FLYING);
	}

	//! The rigging of the cargo below (null: a jumper, or a load without any)
	protected R3D_CargoRiggingComponent CargoRig()
	{
		if (m_bJumper)
			return null;
		return R3D_CargoRiggingComponent.Find(GetLoad());
	}

	protected ref array<ref R3D_ClusterCanopy> m_aCluster;	// the further canopies of a cluster; null: not looked at yet
	protected vector m_aLean[4];				// how this canopy leans in its cluster, about the slings' meeting point

	//! Canopies drawn for this load
	protected int ClusterCount()
	{
		if (m_bJumper || m_sClusterCanopy.IsEmpty())
			return 1;
		return Math.ClampInt(Math.Ceil(m_fAreaScale - 0.15), 1, Math.Max(m_iClusterMost, 1));
	}

	//! The lean of canopy i of n: side by side on a ring round the vertical, from five on with one in the middle
	protected void ClusterLean(int i, int n, out vector mat[4])
	{
		Math3D.MatrixIdentity4(mat);
		int ring = n;
		if (n >= 5)
			ring = n - 1;
		if (n <= 1 || i >= ring)
			return;
		float spread = m_fClusterSpread * Math.DEG2RAD;
		float lean = Math.Asin(Math.Min(Math.Sin(spread) / Math.Sin(Math.PI / ring), 0.7));
		if (ring < n)
			lean = Math.Max(lean, spread * 2);
		float round = Math.PI2 * i / ring;
		vector axis = Vector(Math.Sin(round), 0, -Math.Cos(round));	// leans toward (cos, sin)
		float c = Math.Cos(lean);
		float s = Math.Sin(lean);
		mat[0] = Rodrigues(vector.Right, axis, c, s);
		mat[1] = Rodrigues(vector.Up, axis, c, s);
		mat[2] = Rodrigues(vector.Forward, axis, c, s);
		vector p = Vector(0, m_fLinkHeight, 0);
		mat[3] = p - (mat[0] * p[0] + mat[1] * p[1] + mat[2] * p[2]);
	}

	//! A canopy with slings hangs over the point where the load wants them to meet, leaning when it is one of a cluster
	override protected void PlaceOnLoad(IEntity load)
	{
		if (!HasSlings())
		{
			super.PlaceOnLoad(load);
			return;
		}
		R3D_CargoRiggingComponent.GetTies(load, m_aTies, m_vLink);
		vector mat[4];
		ClusterLean(0, ClusterCount(), mat);
		mat[3] = mat[3] + m_vLink - vector.Up * m_fLinkHeight;
		IEntity canopy = GetOwner();
		canopy.SetLocalTransform(mat);
		canopy.Update();
		m_bPlacedOnLoad = true;
	}

	//! Every machine that draws, once the canopy is open: the other canopies of the cluster
	protected void MakeCluster()
	{
		m_aCluster = {};
		int n = ClusterCount();
		if (n < 2 || System.IsConsoleApp())
			return;
		Resource res = Resource.Load(m_sClusterCanopy);
		if (!res || !res.IsValid())
		{
			Print("ZEL_ParachuteComponent: cannot load " + m_sClusterCanopy, LogLevel.ERROR);
			return;
		}
		vector first[4];
		ClusterLean(0, n, first);
		for (int i = 1; i < n; i++)
		{
			vector lean[4], local[4];
			ClusterLean(i, n, lean);
			Math3D.MatrixInvMultiply4(first, lean, local);
			R3D_ClusterCanopy c = R3D_ClusterCanopy.Make(GetOwner(), res, local, i);
			if (c)
				m_aCluster.Insert(c);
		}
	}

	static const string SLING_BONE = "sling_%1";
	protected ref array<int> m_aSlingBones;		// ids of the sling bones; empty: this canopy has none
	protected ref array<vector> m_aSlingRest;	// where each rests, the canopy's frame
	protected ref array<vector> m_aTies = {};	// where the load wants them, the load's frame

	protected vector m_vLink;					// where the load wants them to meet, the load's frame

	//! A sling bone's offset that shrinks the sling into the hardware it hangs from
	static void SlingAway(vector rest, float linkHeight, out vector mat[4])
	{
		Math3D.MatrixIdentity4(mat);
		for (int a = 0; a < 3; a++)
			mat[a] = mat[a] * 0.001;
		mat[3] = Vector(0, linkHeight, 0) - rest;
	}

	protected bool HasSlings()
	{
		if (m_aSlingBones)
			return !m_aSlingBones.IsEmpty();
		Animation anim = GetOwner().GetAnimation();
		if (!anim)
			return false;
		m_aSlingBones = {};
		m_aSlingRest = {};
		for (int i = 0; i < 4; i++)
		{
			int bone = anim.GetBoneIndex(string.Format(SLING_BONE, i));
			if (bone == -1)
			{
				m_aSlingBones.Clear();
				return false;
			}
			m_aSlingBones.Insert(bone);
			vector rest = m_vSlingRest;
			if (i == 1 || i == 2)
				rest[0] = -rest[0];
			if (i >= 2)
				rest[2] = -rest[2];
			m_aSlingRest.Insert(rest);
		}
		return true;
	}

	//! Cargo: the canopy with the point where its slings meet over the load where that load wants it, and each sling from
	//! there to its ring on the load. Every frame: the canopy's animation writes the bones too.
	protected void UpdateSlings(IEntity load)
	{
		if (!load || System.IsConsoleApp() || !HasSlings())
			return;
		IEntity canopy = GetOwner();
		Animation anim = canopy.GetAnimation();
		if (m_aTies.IsEmpty())
			R3D_CargoRiggingComponent.GetTies(load, m_aTies, m_vLink);
		bool away = m_bLanded || m_fCollapseStart >= 0;	// the canopy has let go of them
		foreach (int i, int bone : m_aSlingBones)
		{
			vector rest = m_aSlingRest[i];
			vector mat[4];
			if (away)
				SlingAway(rest, m_fLinkHeight, mat);
			else
			{
				Math3D.MatrixIdentity4(mat);
				// the ring on this sling's side of the load
				foreach (vector tie : m_aTies)
				{
					if ((tie[0] - m_vLink[0]) * rest[0] > 0 && (tie[2] - m_vLink[2]) * rest[2] > 0)
						mat[3] = canopy.CoordToLocal(load.CoordToParent(tie)) - rest;
				}
			}
			anim.SetBoneMatrix(canopy, bone, mat);
		}
	}

	protected bool m_bClothAway;				// the cloth is shrunk away (a launched jumper's packed canopy)

	static const string CLOTH_BONE = "canopy_root";	// root of an animated canopy's rig (others name theirs in m_sCollapseBone)

	//! The rig's root bone at its full size, or shrunk to nothing
	protected bool ScaleCloth(bool full)
	{
		Animation anim = GetOwner().GetAnimation();
		if (!anim)
			return false;
		string name = m_sCollapseBone;
		if (name.IsEmpty())
			name = CLOTH_BONE;
		TNodeId bone = anim.GetBoneIndex(name);
		if (bone == -1)	// a bone id is a hash: it can be negative
			return false;
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		if (!full)
		{
			for (int i = 0; i < 3; i++)
				mat[i] = mat[i] * 0.001;
		}
		return anim.SetBoneMatrix(GetOwner(), bone, mat);
	}

	//! The slope of the ground (or water) around a point: its normal, from the heights 3 m to each side
	protected vector GroundNormal(vector pos)
	{
		float span = 3;
		float dx = GroundBelow(pos + Vector(span, 0, 0)) - GroundBelow(pos - Vector(span, 0, 0));
		float dz = GroundBelow(pos + Vector(0, 0, span)) - GroundBelow(pos - Vector(0, 0, span));
		vector normal = Vector(-dx, 2 * span, -dz);
		normal.Normalize();
		// steeper than cloth would lie on: no more than 35 degrees from level
		if (normal[1] < 0.82)
			return vector.Up;
		return normal;
	}

	//! Height and slope of what the cloth comes to lie on below a point: a roof or a deck when there is one, else the
	//! ground (its slope taken 4 m out, where the cloth falls: the canopy falls toward -toZ). Not trees, people or
	//! anything that moves: the cloth goes past those to the ground.
	protected float RestSurface(vector pos, vector toZ, out vector normal)
	{
		float ground = GroundBelow(pos);
		float roof = RoofBelow(pos, ground, normal);
		if (roof > ground)
			return roof;
		normal = GroundNormal(pos - toZ * 4);
		return ground;
	}

	//! A jumper's canopy turns smoothly to hang against the airflow (no pendulum about the jumper): trailing back just
	//! after it opens at the aircraft's speed, then overhead; the jumper is held upright until it opens. It turns about
	//! the centre of mass (the prefab's, between jumper and canopy), so the jumper swings under the canopy.
	protected void AlignCanopy(Physics ph, IEntity body)
	{
		if (m_fAlignRate <= 0)
			return;
		vector want = vector.Up;
		if (m_fOpenedAt >= 0)
		{
			vector flow = ph.GetVelocity() + WindVector();
			if (flow.Length() > 1)
			{
				want = -flow.Normalized();
				float maxTilt = m_fMaxTilt * Math.DEG2RAD;
				if (want[1] < Math.Cos(maxTilt))
				{
					vector level = Vector(want[0], 0, want[2]);
					want = vector.Up;
					if (level.Length() > 0.001)
						want = level.Normalized() * Math.Sin(maxTilt) + vector.Up * Math.Cos(maxTilt);
				}
			}
		}
		vector up = body.GetWorldTransformAxis(1);
		vector axis = Vector(up[1] * want[2] - up[2] * want[1], up[2] * want[0] - up[0] * want[2], up[0] * want[1] - up[1] * want[0]);
		float s = axis.Length();
		float angle = Math.Atan2(s, vector.Dot(up, want));
		vector turn = vector.Zero;
		if (s > 0.0001)
			turn = axis * (angle * m_fAlignRate / s);
		// its own turn about the lines stays (damped in ApplyDrag)
		vector w = ph.GetAngularVelocity();
		ph.SetAngularVelocity(turn + up * vector.Dot(w, up));
	}

	//------------------------------------------------------------------------------------------------
	//! Every machine that draws: the empty canopy falls over downwind and crumples, over m_fCollapseTime. A canopy with
	//! a rig tips its root bone (the jumper's canopy, whose body has stopped); one without tips the whole canopy (cargo,
	//! where it rides on the load). Visual only: nothing replicates, each machine plays it from the landing.
	override protected void StartCollapse()
	{
		// the collider (the open canopy's shape) would stand on in the air: off on every machine, the server's too
		SetPackedCollision(true);
		if (m_fCollapseStart >= 0 || m_fCollapseTime <= 0 || System.IsConsoleApp())
			return;
		// the graph is not ready yet: started when it is (see UpdateAnimation)
		if (AwaitsGraph())
		{
			if (m_fCollapseAskedAt < 0)
				m_fCollapseAskedAt = Now();
			return;
		}
		IEntity canopy = GetOwner();
		// downwind: where the air moves (the wind vector is the airflow it adds, so against it); calm: behind the canopy
		vector dir = -WindVector();
		dir[1] = 0;
		if (dir.Length() < 1)
			dir = -canopy.GetWorldTransformAxis(2);
		vector local = canopy.VectorToLocal(dir);
		local[1] = 0;
		if (local.Length() < 0.01)
			local = "0 0 -1";
		local.Normalize();
		m_vCollapseDir = local;
		m_vPivotHere = m_vCollapsePivot;
		// on the ground below the canopy's origin (a jumper's seat, the top of the cargo): it lies flat there
		vector origin = canopy.GetOrigin();
		vector restNormal;
		float rest = RestSurface(origin, -dir.Normalized(), restNormal);
		m_vPivotHere[1] = m_vPivotHere[1] - Math.Clamp(origin[1] - rest, 0, 5);
		if (IsAnimated())
		{
			// the clip does the crumpling and falls toward the canopy's -Z: the canopy is turned so that is downwind,
			// and lowered so the cloth ends on the ground here
			m_fCollapseDrop = Math.Clamp(origin[1] - rest, 0, 8) - m_fCollapseGround;
			// a jumper's canopy has its own movement replication, which would keep putting a remote copy back where
			// it landed: it has stopped, so that is switched off here and the collapse places it on each machine
			StopRemotePlacement();
			// placed in the world from here on (cargo may have tipped over, and may still roll): from how the canopy
			// stands now to upright with its -Z downwind
			canopy.GetWorldTransform(m_aCollapseRest);
			m_vCollapseToZ = -dir.Normalized();
			// it ends lying flat on the ground it fell on: along the slope there, never standing up from it
			m_vCollapseUp = restNormal;
		}
		else if (!m_sCollapseBone.IsEmpty())
		{
			Animation anim = canopy.GetAnimation();
			if (anim)
				m_iCollapseBone = anim.GetBoneIndex(m_sCollapseBone);
			if (m_iCollapseBone == -1)
			{
				Print("ZEL_ParachuteComponent: no bone " + m_sCollapseBone + " to collapse the canopy", LogLevel.WARNING);
				return;
			}
			anim.GetBoneMatrix(m_iCollapseBone, m_aCollapseRest);
		}
		else
			canopy.GetLocalTransform(m_aCollapseRest);
		// timed from the landing, also when the graph came later: the canopy is removed on time either way
		m_fCollapseStart = Now();
		if (m_fCollapseAskedAt >= 0)
			m_fCollapseStart = m_fCollapseAskedAt;
	}

	protected void UpdateCollapse()
	{
		if (m_fCollapseStart < 0)
			return;
		if (m_bCollapsed)
		{
			// cloth on the ground stays where it fell, also when the cargo it is attached to still slides or rolls
			if (IsAnimated() && GetOwner().GetParent())
				UpdateAnimatedCollapse(1);
			return;
		}
		float k = Math.Clamp((Now() - m_fCollapseStart) / m_fCollapseTime, 0, 1);
		if (k >= 1)
			m_bCollapsed = true;
		if (IsAnimated())
		{
			UpdateAnimatedCollapse(k);
			return;
		}
		// it leans slowly, then flops down; it crumples as it goes
		float angle = m_fCollapseTilt * Math.DEG2RAD * k * k;
		float ease = k * (2 - k);
		float scale = 1 + (m_fCollapseScale - 1) * ease;
		float flat = 1 + (m_fCollapseFlatten - 1) * ease;
		vector tip[4];
		CollapseMatrix(angle, scale, flat, tip);
		IEntity canopy = GetOwner();
		vector res[4];
		if (m_iCollapseBone != -1)
		{
			// the bone's offset from its rest pose, in its own frame: rest^-1 * tip * rest
			vector tipped[4];
			Math3D.MatrixMultiply4(tip, m_aCollapseRest, tipped);
			Math3D.MatrixInvMultiply4(m_aCollapseRest, tipped, res);
			Animation anim = canopy.GetAnimation();
			if (anim)
				anim.SetBoneMatrix(canopy, m_iCollapseBone, res);
		}
		else
		{
			Math3D.MatrixMultiply4(m_aCollapseRest, tip, res);
			canopy.SetLocalTransform(res);
		}
		canopy.Update();
	}

	//! An animated canopy: turned about its own up axis toward downwind while it is still standing (the first third),
	//! and lowered to the ground as the clip brings it down
	protected void UpdateAnimatedCollapse(float k)
	{
		float turn = Math.Clamp(k * 3, 0, 1);
		turn = turn * turn * (3 - 2 * turn);
		vector res[4];
		CollapsePose(m_aCollapseRest, m_vCollapseToZ, k, turn, res);
		IEntity canopy = GetOwner();
		// the others of a cluster ride on this one: how they stood is noted before it moves
		if (m_aCluster)
		{
			foreach (R3D_ClusterCanopy rider : m_aCluster)
				rider.StartFall();
		}
		canopy.SetWorldTransform(res);
		canopy.Update();
		if (!m_aCluster)
			return;
		// the others of a cluster fall the same way, fanned out
		foreach (int i, R3D_ClusterCanopy other : m_aCluster)
		{
			float fan = Math.Ceil((i + 1) * 0.5) * CLUSTER_FAN * Math.DEG2RAD;
			if (i % 2 == 1)
				fan = -fan;
			vector toZ = Rodrigues(m_vCollapseToZ, vector.Up, Math.Cos(fan), Math.Sin(fan));
			CollapsePose(other.m_aRest, toZ, k, turn, res);
			other.Place(res);
		}
	}

	static const float CLUSTER_FAN = 32;	// degrees between neighbours of a cluster lying on the ground

	//! Where a canopy that stood at `rest` is, k of the way through its collapse
	protected void CollapsePose(vector rest[4], vector toZ, float k, float turn, out vector res[4])
	{
		// turned by heading, the short way round: blending the two directions would flip it when they are opposite
		vector from = rest[2];
		float heading = Math.Atan2(toZ[0], toZ[2]) - Math.Atan2(from[0], from[2]);
		if (heading > Math.PI)
			heading -= Math.PI2;
		else if (heading < -Math.PI)
			heading += Math.PI2;
		float c = Math.Cos(heading * turn);
		float s = Math.Sin(heading * turn);
		vector forward = Vector(from[0] * c + from[2] * s, from[1] * (1 - turn), from[2] * c - from[0] * s);
		UprightBasis(vector.Lerp(rest[1], m_vCollapseUp, turn), forward, toZ, res);
		res[3] = rest[3] - vector.Up * (m_fCollapseDrop * k * k);
	}

	//! Axes with the given up and, as near as that allows, the given forward (`spare` when forward runs along up)
	protected void UprightBasis(vector up, vector forward, vector spare, out vector mat[4])
	{
		if (up.Length() < 0.001)
			up = vector.Up;
		up.Normalize();
		vector z = forward - up * vector.Dot(forward, up);
		if (z.Length() < 0.01)
			z = spare - up * vector.Dot(spare, up);
		if (z.Length() < 0.01)
			z = Vector(up[1], -up[0], 0);
		z.Normalize();
		mat[0] = Cross(up, z);
		mat[1] = up;
		mat[2] = z;
	}

	protected vector Cross(vector a, vector b)
	{
		return Vector(a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]);
	}

	//------------------------------------------------------------------------------------------------
	//! The canopy has a rig and an animation graph with the Open variable (the R3D canopies); the plain ones do not
	bool IsAnimated()
	{
		return m_iVarOpen >= 0;
	}

	//! It has an animation controller whose variables could not be bound so far, and may still be. A canopy collapsed by
	//! a bone has no such graph: nothing to wait for.
	protected bool AwaitsGraph()
	{
		return !IsAnimated() && m_AnimCtrl && m_sCollapseBone.IsEmpty() && m_iAnimBindTries < 120;
	}

	protected void BindAnimation(IEntity owner)
	{
		m_AnimCtrl = AnimationControllerComponent.Cast(owner.FindComponent(AnimationControllerComponent));
		if (!m_AnimCtrl)
			return;
		m_iVarOpen = m_AnimCtrl.BindFloatVariable(ANIM_VAR_OPEN);
		m_iVarWind = m_AnimCtrl.BindFloatVariable(ANIM_VAR_WIND);
		m_iVarCollapse = m_AnimCtrl.BindFloatVariable(ANIM_VAR_COLLAPSE);
	}

	//! Every machine that draws: opening (timed from when this machine saw it open, over m_fOpenTime like the drag),
	//! the billow's liveliness from the wind and from how fast the canopy is carried sideways, and the collapse
	protected void UpdateAnimation(float timeSlice)
	{
		if (System.IsConsoleApp())
			return;
		// timed from when it opened, also while the graph is not ready
		float now = Now();
		if (IsOpen() && m_fAnimOpenedAt < 0)
			m_fAnimOpenedAt = now;
		// a copy created by replication can have its graph ready only after the first frames: bound again until it is
		if (AwaitsGraph())
		{
			m_iAnimBindTries++;
			BindAnimation(GetOwner());
			// ready (or given up on): what it was waiting to show
			if (!AwaitsGraph())
			{
				ShowStreamedState();
				if (m_bLanded)
					StartCollapse();
			}
		}
		if (!IsAnimated())
			return;
		float open = 0;
		if (m_bAnimOpenSettled)
			open = 1;
		else if (m_fAnimOpenedAt >= 0)
		{
			open = 1;
			if (OpenTime() > 0)
				open = Math.Clamp((now - m_fAnimOpenedAt) / OpenTime(), 0, 1);
		}
		float collapse = 0;
		if (m_bCollapsed)
			collapse = 1;
		else if (m_fCollapseStart >= 0 && m_fCollapseTime > 0)
			collapse = Math.Clamp((now - m_fCollapseStart) / m_fCollapseTime, 0, 1);
		// the billow only shows on a full canopy in the air: packed, opening or coming down it costs nothing
		if (open >= 1 && collapse <= 0)
			UpdateAnimWind(timeSlice);
		ShowAnimVariable(m_iVarOpen, open, m_fShownOpen);
		ShowAnimVariable(m_iVarWind, m_fAnimWind, m_fShownWind);
		ShowAnimVariable(m_iVarCollapse, collapse, m_fShownCollapse);
		if (!m_aCluster && !m_bCollapsed && IsOpen() && !m_bJumper && m_bPlacedOnLoad)
			MakeCluster();
		if (m_aCluster)
		{
			foreach (R3D_ClusterCanopy c : m_aCluster)
			{
				c.Show(open, m_fAnimWind, collapse, now);
				if (HasSlings())
					c.HideSlings(m_aSlingBones, m_aSlingRest, m_fLinkHeight);
			}
		}
	}

	//! Airflow across the canopy: the wind, and the canopy's own drift (from its movement on this machine, which a
	//! remote copy has too)
	protected void UpdateAnimWind(float timeSlice)
	{
		vector pos = GetOwner().GetOrigin();
		vector vel = vector.Zero;
		if (m_bAnimLastPosSet && timeSlice > 0.0001)
			vel = (pos - m_vAnimLastPos) * (1 / timeSlice);
		m_vAnimLastPos = pos;
		m_bAnimLastPosSet = true;
		vector wind = WindVector();
		vector across = vel + wind;
		across[1] = 0;
		float want = 0;
		if (m_fGustWind > 0)
			want = Math.Clamp((wind.Length() * 0.7 + across.Length() * 0.3) / m_fGustWind, 0, 1);
		m_fAnimWind = m_fAnimWind + (want - m_fAnimWind) * Math.Clamp(timeSlice * 0.8, 0, 1);
	}

	//! A graph variable is written only when it has changed
	protected void ShowAnimVariable(int id, float value, inout float shown)
	{
		// small steps are skipped, but never the last one onto 0 or 1 (the clip's end pose)
		if (id < 0 || value == shown || (value > 0 && value < 1 && Math.AbsFloat(value - shown) < 0.0005))
			return;
		shown = value;
		m_AnimCtrl.SetFloatVariable(id, value);
	}

	//! A canopy that reaches this machine already open or already down (streamed in, or a late joiner) is shown that
	//! way at once: the opening and the collapse are only played for a change this machine saw happen
	protected void ShowStreamedState()
	{
		if (!IsAnimated() || Simulates())
			return;
		if (m_bArrivedOpen)
			m_bAnimOpenSettled = true;
		if (m_bArrivedDown && m_fCollapseStart < 0)
		{
			StopCanopy();
			StartCollapse();
			if (m_fCollapseStart >= 0)
			{
				m_bCollapsed = true;
				UpdateAnimatedCollapse(1);
			}
		}
	}

	//! Tests: what this machine's copy is showing (0..1 each; -1 when the canopy is not animated)
	float GetAnimOpen()
	{
		if (!IsAnimated())
			return -1;
		return m_AnimCtrl.GetFloatVariable(m_iVarOpen);
	}

	float GetAnimWind()
	{
		if (m_iVarWind < 0)
			return -1;
		return m_AnimCtrl.GetFloatVariable(m_iVarWind);
	}

	float GetAnimCollapse()
	{
		if (m_iVarCollapse < 0)
			return -1;
		return m_AnimCtrl.GetFloatVariable(m_iVarCollapse);
	}

	//! In the canopy's frame: turned by angle (radians) about the level axis through the pivot that tips its top
	//! downwind, scaled about the pivot, then squashed toward the ground by flat (the tipped dome would stand on edge)
	protected void CollapseMatrix(float angle, float scale, float flat, out vector mat[4])
	{
		vector d = m_vCollapseDir;
		vector axis = Vector(d[2], 0, -d[0]);	// up x downwind: turning up about it leans it downwind
		float c = Math.Cos(angle);
		float s = Math.Sin(angle);
		mat[0] = Rodrigues(vector.Right, axis, c, s) * scale;
		mat[1] = Rodrigues(vector.Up, axis, c, s) * scale;
		mat[2] = Rodrigues(vector.Forward, axis, c, s) * scale;
		for (int i = 0; i < 3; i++)
		{
			vector a = mat[i];
			a[1] = a[1] * flat;
			mat[i] = a;
		}
		vector p = m_vPivotHere;
		mat[3] = p - (mat[0] * p[0] + mat[1] * p[1] + mat[2] * p[2]);
	}

	protected static vector Rodrigues(vector v, vector axis, float c, float s)
	{
		vector cross = Vector(axis[1] * v[2] - axis[2] * v[1], axis[2] * v[0] - axis[0] * v[2], axis[0] * v[1] - axis[1] * v[0]);
		return v * c + cross * s + axis * (vector.Dot(axis, v) * (1 - c));
	}

	//! Tests: the collapse has started / finished on this machine
	bool IsCollapsing()
	{
		return m_fCollapseStart >= 0;
	}

	bool IsCollapsed()
	{
		return m_bCollapsed;
	}
}

//! One more canopy of a cluster, drawn on this machine only: it moves with the first and shows the same animation
class R3D_ClusterCanopy
{
	IEntity m_Entity;
	vector m_aRest[4];			// world: how it stood when the collapse began
	protected bool m_bFalls;
	protected AnimationControllerComponent m_Anim;
	protected int m_iOpen = -1;
	protected int m_iWind = -1;
	protected int m_iCollapse = -1;
	protected float m_fLate;	// its share of being behind the first: they never move as one

	static R3D_ClusterCanopy Make(notnull IEntity first, notnull Resource res, vector local[4], int index)
	{
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.LOCAL;
		sp.Parent = first;
		for (int i = 0; i < 4; i++)
			sp.Transform[i] = local[i];
		IEntity e = GetGame().SpawnEntityPrefabLocal(res, first.GetWorld(), sp);
		if (!e)
			return null;
		R3D_ClusterCanopy c = new R3D_ClusterCanopy();
		c.m_Entity = e;
		int behind = index % 3;
		c.m_fLate = 0.06 + 0.05 * behind;
		c.m_Anim = AnimationControllerComponent.Cast(e.FindComponent(AnimationControllerComponent));
		return c;
	}

	void Show(float open, float wind, float collapse, float now)
	{
		if (!m_Entity || !m_Anim)
			return;
		if (m_iOpen < 0)
		{
			m_iOpen = m_Anim.BindFloatVariable(R3D_ParachuteCloth.ANIM_VAR_OPEN);
			m_iWind = m_Anim.BindFloatVariable(R3D_ParachuteCloth.ANIM_VAR_WIND);
			m_iCollapse = m_Anim.BindFloatVariable(R3D_ParachuteCloth.ANIM_VAR_COLLAPSE);
			if (m_iOpen < 0)
				return;
		}
		m_Anim.SetFloatVariable(m_iOpen, Behind(open));
		m_Anim.SetFloatVariable(m_iWind, Math.Clamp(wind + 0.2 * Math.Sin(now * 0.7 + m_fLate * 40), 0, 1));
		m_Anim.SetFloatVariable(m_iCollapse, Behind(collapse));
	}

	//! 0 and 1 stay; between them a little later than the first
	protected float Behind(float k)
	{
		if (k >= 1)
			return 1;
		return Math.Clamp((k - m_fLate) / (1 - m_fLate), 0, 1);
	}

	//! The first canopy draws the slings: here they are put away where they would meet
	void HideSlings(notnull array<int> bones, notnull array<vector> rest, float linkHeight)
	{
		if (!m_Entity)
			return;
		Animation anim = m_Entity.GetAnimation();
		if (!anim)
			return;
		foreach (int i, int bone : bones)
		{
			vector mat[4];
			R3D_ParachuteCloth.SlingAway(rest[i], linkHeight, mat);
			anim.SetBoneMatrix(m_Entity, bone, mat);
		}
	}

	void StartFall()
	{
		if (m_bFalls || !m_Entity)
			return;
		m_bFalls = true;
		m_Entity.GetWorldTransform(m_aRest);
	}

	void Place(vector mat[4])
	{
		if (!m_Entity)
			return;
		m_Entity.SetWorldTransform(mat);
		m_Entity.Update();
	}
}
