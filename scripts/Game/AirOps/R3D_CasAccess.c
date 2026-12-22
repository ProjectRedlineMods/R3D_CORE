//! Common radio eligibility and server-side supply accounting for player-requested CAS.
class R3D_CasAccess
{
	static Faction PlayerFaction(int id)
	{
		Faction faction = SCR_FactionManager.SGetPlayerFaction(id);
		if (faction)
			return faction;
		IEntity character = GetGame().GetPlayerManager().GetPlayerControlledEntity(id);
		if (character)
			return SCR_FactionManager.SGetFaction(character);
		return null;
	}

	static string WhyNot(IEntity user)
	{
		if (!user)
			return "No active character";
		CharacterControllerComponent controller = CharacterControllerComponent.Cast(user.FindComponent(CharacterControllerComponent));
		if (!controller || controller.IsDead())
			return "You must be alive to request CAS";
		Faction faction = SCR_FactionManager.SGetFaction(user);
		if (!faction || faction.GetFactionKey() != "US")
			return "CAS is available to US forces only";
		if (!R3D_VF17PanelComponent.RankAllows(user, SCR_ECharacterRank.LIEUTENANT))
			return "CAS requires Lieutenant or higher";
		if (!R3D_VF17PanelComponent.HasLongRangeRadio(user))
			return "CAS requires a backpack radio";
		return "";
	}

	//! Standalone missions have no Conflict supply economy.
	protected static bool UsesSupplies(int cost)
	{
		SCR_GameModeCampaign campaign = SCR_GameModeCampaign.GetInstance();
		return cost > 0 && campaign && campaign.IsResourceTypeEnabled(EResourceType.SUPPLIES);
	}

	static bool Unlimited(SCR_ResourceComponent resources)
	{
		if (!resources.IsResourceTypeEnabled(EResourceType.SUPPLIES))
			return true;
		SCR_ResourceConsumer consumer = SCR_ResourceSystemHelper.GetAvailableResourceConsumer(resources);
		return consumer && !consumer.IsConsuming();
	}

	//! Select one friendly base that can fund the full request. Never split a debit between bases.
	static string FindFunding(IEntity user, int cost, out SCR_CampaignMilitaryBaseComponent base)
	{
		base = null;
		if (!UsesSupplies(cost))
			return "";
		if (!user)
			return "No active character";
		Faction faction = SCR_FactionManager.SGetFaction(user);
		if (!faction || faction.GetFactionKey() != "US")
			return "CAS is available to US forces only";
		SCR_CampaignMilitaryBaseManager manager = SCR_GameModeCampaign.GetInstance().GetBaseManager();
		array<SCR_CampaignMilitaryBaseComponent> bases = {};
		if (!manager || manager.GetBases(bases, faction) == 0)
			return "No friendly base available for CAS";

		float nearest = 1e12;
		foreach (SCR_CampaignMilitaryBaseComponent candidate : bases)
		{
			if (!candidate || !candidate.GetOwner())
				continue;
			float distance = vector.DistanceXZ(user.GetOrigin(), candidate.GetOwner().GetOrigin());
			if (distance >= nearest)
				continue;
			SCR_ResourceComponent resources = candidate.GetResourceComponent();
			if (!resources)
				continue;
			if (!Unlimited(resources) && (candidate.GetSupplies() < cost || !resources.GetGenerator(EResourceGeneratorID.DEFAULT, EResourceType.SUPPLIES)))
				continue;
			base = candidate;
			nearest = distance;
		}
		if (!base)
			return string.Format("CAS requires %1 supplies at one friendly base", cost);
		return "";
	}

	//! Recheck the selected base immediately before launch. AddSupplies(-cost) checks the entire
	//! request before consuming, then refreshes the base's spawn and supply state.
	static bool Charge(SCR_CampaignMilitaryBaseComponent base, int cost)
	{
		if (!Replication.IsServer())
			return false;
		if (!UsesSupplies(cost))
			return true;
		if (!base || !base.GetFaction() || base.GetFaction().GetFactionKey() != "US")
			return false;
		SCR_ResourceComponent resources = base.GetResourceComponent();
		if (!resources)
			return false;
		if (Unlimited(resources))
			return true;
		SCR_ResourceGenerator generator = resources.GetGenerator(EResourceGeneratorID.DEFAULT, EResourceType.SUPPLIES);
		float before = base.GetSupplies();
		if (!generator || before < cost)
			return false;

		base.AddSupplies(-cost);
		float spent = before - base.GetSupplies();
		if (Math.AbsFloat(spent - cost) < 0.01)
			return true;
		// A custom consumer may debit a fraction. AddSupplies only accepts whole units.
		if (spent > 0)
		{
			generator.RequestGeneration(spent);
			if (Math.AbsFloat(before - base.GetSupplies()) >= 0.01)
				Print("R3D CAS: incomplete supply rollback at " + base.GetBaseName(), LogLevel.ERROR);
		}
		return false;
	}

	//! Called immediately if a paid launch fails.
	static void Refund(SCR_CampaignMilitaryBaseComponent base, int cost)
	{
		if (!Replication.IsServer() || !base || !UsesSupplies(cost))
			return;
		SCR_ResourceComponent resources = base.GetResourceComponent();
		if (!resources || Unlimited(resources))
			return;
		float before = base.GetSupplies();
		// The base may have refilled since. More than fits would be refused as a whole.
		cost = Math.Min(cost, Math.Floor(base.GetSuppliesMax() - before));
		if (cost <= 0)
			return;
		base.AddSupplies(cost);
		if (Math.AbsFloat(base.GetSupplies() - before - cost) >= 0.01)
			Print("R3D CAS: incomplete launch refund at " + base.GetBaseName(), LogLevel.ERROR);
	}
}
