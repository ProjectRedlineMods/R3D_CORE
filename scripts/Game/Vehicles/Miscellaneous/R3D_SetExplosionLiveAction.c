class R3D_SetExplosionLiveAction : ScriptedUserAction
{
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// the action runs on every machine; only the server arms it
		if (!Replication.IsServer())
			return;
		BaseTriggerComponent triggerComp = BaseTriggerComponent.Cast(pOwnerEntity.FindComponent(BaseTriggerComponent));
		if (triggerComp) 
		{
			triggerComp.SetLive();
		}
	}
	
	override bool CanBePerformedScript(IEntity user) 
	{ 
		return R3D_CrewAccess.IsFit(user);
	}
	
	override bool GetActionNameScript(out string outName) 
	{
		outName = "Set Explosive Live";
		return true;
	}	
}