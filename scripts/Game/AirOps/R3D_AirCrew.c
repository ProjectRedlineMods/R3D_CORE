//! Takes the AI crew and the aircraft of a finished flight away (supply flights, drops and air missions).
//! A game master may have taken control of one of the crew meanwhile: that flight is theirs then and is left as it is.
class R3D_AirCrew
{
	//! A part the air systems cannot fly this aircraft without, "" when it has them all. Without the controller or the flight
	//! model a flight would be paid for and its crew seated, and it would then stand still or stop with a script error.
	static string MissingPart(notnull Resource prefab)
	{
		array<typename> parts = {R3D_AutopilotComponent, ADM_AirplaneInput, ADM_AirplaneControllerComponent, ADM_FixedWingSimulation};
		foreach (typename part : parts)
		{
			if (!prefab.IsValid() || !Has(prefab.GetResource().ToBaseContainer(), part))
				return part.ToString();
		}
		return "";
	}

	//! Also inside other components: the airplane controller sits within the seats' component
	protected static bool Has(BaseContainer source, typename part)
	{
		if (!source)
			return false;
		BaseContainerList components = source.GetObjectArray("components");
		if (!components)
			return false;
		for (int i; i < components.Count(); i++)
		{
			BaseContainer component = components.Get(i);
			if (!component)
				continue;
			typename type = component.GetClassName().ToType();
			if ((type && type.IsInherited(part)) || Has(component, part))
				return true;
		}
		return false;
	}

	//! Server, before it is seated: this crew member flies for the given faction. An aircraft without factions of its own flies
	//! for anyone, and with its usual crew it would belong to the wrong side: the game would put troops of the other side out.
	static void Join(IEntity who, string factionKey)
	{
		if (!who || factionKey.IsEmpty())
			return;
		FactionAffiliationComponent side = FactionAffiliationComponent.Cast(who.FindComponent(FactionAffiliationComponent));
		if (side && side.GetAffiliatedFactionKey() != factionKey)
			side.SetAffiliatedFactionByKey(factionKey);
	}

	//! A player controls one of these
	static bool HasPlayer(notnull array<IEntity> people)
	{
		foreach (IEntity who : people)
		{
			if (who && SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(who) > 0)
				return true;
		}
		return false;
	}

	//! A player controls someone in one of its seats
	static bool HasPlayerAboard(IEntity aircraft)
	{
		if (!aircraft)
			return false;
		BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(aircraft.FindComponent(BaseCompartmentManagerComponent));
		if (!seats)
			return false;
		array<BaseCompartmentSlot> all = {};
		seats.GetCompartments(all);
		array<IEntity> people = {};
		foreach (BaseCompartmentSlot seat : all)
		{
			if (seat)
				people.Insert(seat.GetOccupant());
		}
		return HasPlayer(people);
	}

	//! Server: the crew and the aircraft are deleted and the list is emptied. With a player among the crew or in another
	//! seat nothing is deleted, and the aircraft may be boarded like any other. Returns whether they were deleted.
	static bool Remove(notnull array<IEntity> crew, IEntity aircraft)
	{
		if (HasPlayer(crew) || HasPlayerAboard(aircraft))
		{
			crew.Clear();
			if (aircraft)
			{
				R3D_AutopilotComponent autopilot = R3D_AutopilotComponent.Cast(aircraft.FindComponent(R3D_AutopilotComponent));
				if (autopilot)
					autopilot.SetNoBoarding(false);
				Print(string.Format("R3D_AirCrew: a player is aboard %1, it stays", aircraft), LogLevel.NORMAL);
			}
			return false;
		}
		foreach (IEntity who : crew)
		{
			if (who)
				SCR_EntityHelper.DeleteEntityAndChildren(who);
		}
		crew.Clear();
		if (aircraft)
			SCR_EntityHelper.DeleteEntityAndChildren(aircraft);
		return true;
	}
}
