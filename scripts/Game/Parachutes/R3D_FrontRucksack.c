//! Somebody who wears a parachute has it on the back, so their own backpack hangs in front, below the reserve. Only the
//! picture moves: the backpack stays where it is worn, with everything in it, and can be opened there. Every machine that
//! draws does this for itself, from the parachute it sees on the character, so nothing has to be sent or undone.
class R3D_FrontRucksack
{
	protected IEntity m_Wearer;
	protected IEntity m_Worn;	// the backpack that is not drawn on the back meanwhile
	protected IEntity m_Model;	// this machine's own model of it

	protected IEntity m_Straps;	// what it hangs on
	protected ResourceName m_sStraps;
	protected ResourceName m_sRadioCase;	// what a backpack radio is carried in, so that no aerial sticks out

	void SetRadioCase(ResourceName model)
	{
		m_sRadioCase = model;
	}

	//! Every frame while the parachute is worn, with the model hung on an entity that keeps the wearer's frame (on: feet)
	void Show(IEntity wearer, notnull IEntity on, vector top, ResourceName straps)
	{
		vector frame[4];
		Math3D.MatrixIdentity4(frame);
		ShowAt(wearer, on, frame, top, false, straps);
	}

	//! frame: what the place is measured from, in the frame of on. The place is the middle of the backpack's upper edge,
	//! or of its lower edge (stands). The straps are made for a wearer whose hips are 0.9345 m up.
	void ShowAt(IEntity wearer, notnull IEntity on, vector frame[4], vector place, bool stands, ResourceName straps)
	{
		IEntity worn;
		if (wearer)
		{
			EquipedLoadoutStorageComponent loadout = EquipedLoadoutStorageComponent.Cast(wearer.FindComponent(EquipedLoadoutStorageComponent));
			if (loadout)
				worn = loadout.GetClothFromArea(LoadoutBackpackArea);
		}
		if (worn != m_Worn || wearer != m_Wearer || (!worn && m_Model))	// (a deleted one leaves m_Worn empty)
		{
			PutBack();	// taken off or swapped meanwhile
			m_Wearer = wearer;
			m_Worn = worn;
			if (worn)
				m_Model = Hang(worn, on);
		}
		if (m_Model)
		{
			Place(frame, place, stands);
			if (straps != m_sStraps)
			{
				if (m_Straps)
					SCR_EntityHelper.DeleteEntityAndChildren(m_Straps);
				m_sStraps = straps;
				m_Straps = R3D_LocalModel.Attach(on, straps);
			}
			if (m_Straps)
			{
				vector mat[4];
				Math3D.MatrixCopy(frame, mat);
				if (frame[3] != vector.Zero)
					mat[3] = vector.Zero - HIPS;
				if (frame[3] != vector.Zero)
					mat[3] = mat[3].Multiply4(frame);
				m_Straps.SetLocalTransform(mat);
				m_Straps.Update();
			}
		}
		// the game draws it again after a change of view and on leaving a seat
		if (m_Worn && m_Model && (m_Worn.GetFlags() & EntityFlags.VISIBLE))
			m_Worn.ClearFlags(EntityFlags.VISIBLE, true);
	}

	void PutBack()
	{
		if (m_Model)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Model);
		if (m_Straps)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Straps);
		m_sStraps = ResourceName.Empty;
		// in a seat the game itself does not draw backpacks, and draws them again when the seat is left
		ChimeraCharacter c = ChimeraCharacter.Cast(m_Wearer);
		if (m_Worn && !(c && c.IsInVehicle()))
			m_Worn.SetFlags(EntityFlags.VISIBLE, true);
		m_Worn = null;
		m_Wearer = null;
	}

	static const vector HIPS = "0 0.9345 -0.0202";	// in the pose the straps were made in

	// a carrying strap or an aerial that sticks out of a radio is no part of the edge it hangs by, m
	static const float MOST_DEEP = 0.32;
	static const float MOST_TALL = 0.4;
	static const float MOST_LONG = 0.7;
	static const float HOOKS_AHEAD = 0.08;	// the hooks of the straps, ahead of the place it hangs at, m

	protected void Place(vector frame[4], vector place, bool stands)
	{
		vector mins, maxs, mat[4], put[4];
		m_Model.GetBounds(mins, maxs);
		bool lies = maxs[2] - mins[2] > maxs[1] - mins[1];
		bool aerial = lies && -mins[2] > 2 * maxs[2];	// a radio lies with its aerial towards the head
		if (lies)
		{
			maxs[1] = Math.Min(maxs[1], mins[1] + MOST_DEEP);
			mins[2] = Math.Max(mins[2], maxs[2] - MOST_LONG);
		}
		else
			maxs[1] = Math.Min(maxs[1], mins[1] + MOST_TALL);
		float half = Math.Min(-mins[0], maxs[0]) + 0.06;	// nor one that sticks out sideways
		if (half > 0.06)
		{
			mins[0] = Math.Max(mins[0], -half);
			maxs[0] = Math.Min(maxs[0], half);
		}
		Math3D.MatrixIdentity4(mat);
		vector edge = Vector((mins[0] + maxs[0]) * 0.5, maxs[1], mins[2]);
		if (stands)
			edge[1] = mins[1];
		if (lies)
		{
			// it lies on its back on the ground, with the straps up: stood up, the straps face the wearer
			mat[1] = -vector.Forward;
			mat[2] = vector.Up;
			edge = Vector((mins[0] + maxs[0]) * 0.5, maxs[2], -maxs[1]);
			if (stands)
				edge[1] = mins[2];
			if (stands && aerial)
			{
				// on the lap the aerial points up; hanging it points away from the jumper's face
				mat[0] = -vector.Right;
				mat[2] = -vector.Up;
				edge = Vector((mins[0] + maxs[0]) * -0.5, -maxs[2], -maxs[1]);
			}
		}
		// a thin one hangs with its middle under the hooks
		if (!stands)
		{
			float deep = maxs[2] - mins[2];
			if (lies)
				deep = maxs[1] - mins[1];
			place[2] = place[2] + Math.Max(0, HOOKS_AHEAD - deep * 0.5);
		}
		mat[3] = place - edge;
		Math3D.MatrixMultiply4(frame, mat, put);
		m_Model.SetLocalTransform(put);
		m_Model.Update();
	}

	//! The model it has when it lies on the ground: the worn one has the character's bones
	protected IEntity Hang(notnull IEntity worn, notnull IEntity on)
	{
		if (!m_sRadioCase.IsEmpty() && worn.FindComponent(BaseRadioComponent))
			return R3D_LocalModel.Attach(on, m_sRadioCase);
		if (!worn.GetPrefabData())
			return null;
		Resource prefab = Resource.Load(worn.GetPrefabData().GetPrefabName());
		IEntityComponentSource cloth = SCR_BaseContainerTools.FindComponentSource(prefab, BaseLoadoutClothComponent);
		ResourceName model;
		if (!cloth || !cloth.Get("ItemModel", model))
			return null;
		return R3D_LocalModel.Attach(on, model);
	}

	void ~R3D_FrontRucksack()
	{
		if (m_Straps)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Straps);
		if (m_Model)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Model);
	}
}
