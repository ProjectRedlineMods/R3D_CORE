//Originaly created by Zelik
//Use: 
//		MUST HAVE R3D-CORE as dependency.
//		Change your helmet item(whatever you wish to use as sound muffler) from GameEntity to ZEL_PilotHelmet.
//		You will need to use a text editor to do this.  Once changed, your item will now utilize the below functions.
modded class SCR_CharacterInventoryStorageComponent
{    
    // Callback when item is added (will be performed locally after server completed the Insert/Move operation)
    override protected void OnAddedToSlot(IEntity item, int slotID)
    {
        super.OnAddedToSlot(item,slotID);
		#ifdef WORKBENCH
        Print(slotID);
		Print(item);
		Print("Test");
		#endif
        ZEL_PilotHelmet helmet = ZEL_PilotHelmet.Cast(item);
        if(helmet)
            helmet.OnAttach();
        
    }
    
    // Callback when item is removed (will be performed locally after server completed the Remove/Move operation)
    override protected void OnRemovedFromSlot(IEntity item, int slotID)
    {
        super.OnRemovedFromSlot(item,slotID);
        
        ZEL_PilotHelmet helmet = ZEL_PilotHelmet.Cast(item);
        if(helmet)
            helmet.OnDetach();
    }

};

[EntityEditorProps(category: "ZEL", description: "PilotHelmet xD")]
class ZEL_PilotHelmetClass : GameEntityClass{};

class ZEL_PilotHelmet : GameEntity
{
	static IEntity activeHelmet = null;

    static const float MUFFLED_VOLUME = 0.1;
    float m_OriginalVolume; //Set players original game master volume value
    protected float m_fAppliedVolume; //What the helmet set it to
    InventoryItemComponent m_InventoryItemComponent;
	protected bool m_bWatching; //Subscribed to the local player controller's controlled-entity change

	//When attaching helmet to player, lower the "Game" master volume to 0.1 to mute game audio
    void OnAttach()
    {
		if(!GetGame().GetPlayerController())
			return;
		// the player may leave this character while it keeps the helmet on (respawn, possessing another entity), or take
		// over one that wears it already: the volume must follow the controlled character, see OnControlledEntityChanged
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if(pc && !m_bWatching){
			pc.m_OnControlledEntityChanged.Insert(OnControlledEntityChanged);
			m_bWatching = true;
		}
		if(GetParent() && GetParent() == GetGame().GetPlayerController().GetControlledEntity())
			Muffle();
    }

    //When helmet removed, return "Game" master volume to the value set in m_OriginalVolume
    void OnDetach()
    {
		Restore();
		StopWatching();
    }

	//Lower the "Game" master volume to 0.1, remembering the players own value (one already below that stays)
	protected void Muffle()
	{
		if(activeHelmet==this)
			return;
		m_OriginalVolume = AudioSystem.GetMasterVolume(0);
		// another helmet already muffles: its stored value is the players own one, not the muffled 0.1
		ZEL_PilotHelmet other = ZEL_PilotHelmet.Cast(activeHelmet);
		if(other && Math.AbsFloat(m_OriginalVolume - other.m_fAppliedVolume) < 0.001)
			m_OriginalVolume = other.m_OriginalVolume;
		m_fAppliedVolume = Math.Min(m_OriginalVolume, MUFFLED_VOLUME);
		AudioSystem.SetMasterVolume(0,m_fAppliedVolume);
		activeHelmet = this;
	}

	//Return "Game" master volume to the value set in m_OriginalVolume, if this helmet muffles it
	protected void Restore()
	{
		if(activeHelmet==this){
			// changed meanwhile (the player's settings, another mod): that value stays
			if(Math.AbsFloat(AudioSystem.GetMasterVolume(0) - m_fAppliedVolume) < 0.001)
				AudioSystem.SetMasterVolume(0,m_OriginalVolume);
			activeHelmet = null;
		}
	}

	protected void StopWatching()
	{
		if(!m_bWatching)
			return;
		m_bWatching = false;
		if(!GetGame())
			return;
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if(pc)
			pc.m_OnControlledEntityChanged.Remove(OnControlledEntityChanged);
	}

	//The local player controls another entity now: full volume when it is not the one wearing this helmet,
	//muffled again when control returns to the wearer
	protected void OnControlledEntityChanged(IEntity from, IEntity to)
	{
		if(to && GetParent() == to)
			Muffle();
		else
			Restore();
	}

    //Set EventMask, Flags, and m_OriginalVolume
    void ZEL_PilotHelmet(IEntitySource src, IEntity parent)
    {
        SetEventMask(EntityEvent.INIT);
        SetFlags(EntityFlags.ACTIVE, true);
    }

    //Cleanup when session ended and reset "Game" master volume to the original value set in m_OriginalVolume
    void ~ZEL_PilotHelmet()
    {
		Restore();
		StopWatching();
    }

};