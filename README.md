# Project Redline: Core

Project Redline is the most comprehensive collection of modded vehicles for Bohemia Interactive's pilot Arma project, Arma Reforger. The Core mod is used by all the other mods as a dependency, and is also a dependency of many other community mods.



Info about our team and mods can be found at [r3dline.net](http://r3dline.net/)



Please read contributing.md before opening any issues or creating pull requests!

## For aircraft mods

Start with [docs/AIRCRAFT_SETUP.md](docs/AIRCRAFT_SETUP.md): the base prefabs, what to set, and how to join the shared systems.
One prompt per cockpit panel, with a close-up of its switches: [docs/CONTROL_PANELS.md](docs/CONTROL_PANELS.md).
Airfields of your own map for AI aircraft: [docs/AIRFIELDS.md](docs/AIRFIELDS.md).
Ground radar, and warning aircraft of your own system: [docs/RADAR.md](docs/RADAR.md).
How far away vehicles are shown, and the server settings for it: [docs/VIEW_RANGE.md](docs/VIEW_RANGE.md).

The Light and Advanced flight models, and the server settings for them: [docs/FLIGHT_MODEL.md](docs/FLIGHT_MODEL.md).

### Walking inside an aircraft (cargo bays, ramps)

Soldiers can stand and walk inside a moving aircraft without sliding out. Core switches this on for every vehicle built on vanilla `Wheeled_Base`, keyed on collider names, so an aircraft mod does not need to override `Character_Base`. (An override replaces the whole prefab, so two mods overriding it would switch each other's aircraft off.)

Name the colliders soldiers stand on with these names (any of them; a model does not need all). Other collider names don't get Core's aircraft limits, so a soldier standing on one can slide out of a moving aircraft (a ramp did, until its name was added).

| Collider | Use |
| --- | --- |
| `UBX_Vehicle_Hull_Floor` | the cargo floor |
| `UBX_Ramp_Main`, `UCX_Ramp_Main`, `UCX_Ramp_Rear`, `UCX_RampPart`, `UCX_IT_Ramp` | ramp parts |
| `UCX_Ramp_Level`, `UCX_Ramp_Closed`, `UCX_RampRear_Closed` | the ramp in its level and closed positions |

The limits (speed, acceleration, tilt before a soldier is thrown off) are in `Configs/CharacterLinking/R3D_AircraftCargo.conf`. They apply to every vehicle that matches, so aircraft mods should not override this config or `Character_Base`: an override would replace Core's for every aircraft and bring back the conflicts this avoids.

For Core maintainers: the entry is the last `LinkingObject` in `Prefabs/Characters/Core/Character_Base.et`, which holds only that entry; the game adds it to vanilla's own prefab. Nothing has to be copied again after a Reforger update.

### Loading an aircraft before play (no hitch when the first one appears)

The first aircraft a game creates loads its meshes and materials in one frame: a large transport held a client's frame for about 100 ms when it first streamed in. Core's `R3D_Preload` creates each registered prefab once when the game starts, out of sight and not replicated, and deletes it the next frame, so later ones cost a few milliseconds. Register your aircraft's base prefab (not each paint variant: they share its meshes) with a modded class that calls `super`, so the lists of several mods add up:

```c
modded class R3D_Preload
{
	override void CollectPrefabs(notnull array<ResourceName> prefabs)
	{
		super.CollectPrefabs(prefabs);
		prefabs.Insert("{GUID}Prefabs/Vehicles/FixedWing/MyAircraft/MyAircraft.et");
	}
}
```

## Q&A



Q: Why are you making R3D_CORE (or just "core") open source?

> We want the community to be able to contribute features to Core directly, and have a convenient way to open issues. Although we try and check every bit of our work for performance, stability, and compatibility issues, on occasion a bug (script crash, inefficient code, floating building, etc…) has slipped by. In the past users would have to contact us directly, or submit a patch mod on top of R3D_CORE. This is not optimal, and we'd like to do better as Core grows.

Q: If the source for Core was already public and visible (through Workbench), why wasn't Core open source before?

> Practical reasons. Actually, R3D_CORE didn't exist when we started project redline and released the UH-60, our first real mod. The issue with storing an entire mod on a git server is mainly size - textures and source models contribute greatly to consumed space, and premium github/gitlab accounts are expensive. There are ways to work around this, but hosting an art drive or self hosting an entire git server just isn't a practical use of our team's time.
> 
>
> Originally we used gitlab because its pricing scheme is _slightly_ more generous than Github. However, once our art repos grew in size, we had to look for other alternatives, and settled on AWS CodeCommit for a git host due to its very practical pricing scheme. Unfortunately, CodeCommit is not as user friendly and its complexity doesn't make bringing new users in to work on it very easy. So, all our art and mod repos will remain closed source - except for Core, which is now open source on Github.

Q: What if I want to help work on one of your projects that isn't in Core?

> Hail us on Discord.

Q: I have a fix or new feature ready but don't know how to use Git. What do I do?

> Again, contact us. If you are willing to help with a fix, feature, item, or art, we can help you with git. Just start by making a Github account.

Q: Can I donate to the project?

> Yes, see below!

## Donating

Donating to the project is the best way to help us out, short of actually doing work on our projects! We have been publishing mods as a team for about a year now, and have dumped thousands of hours (and some of our own money) into our work. We are thankful for any donation, whether it helps us buy a coffee or an expensive asset or tool!



You can paypal me at the following e-mail address: willb0102@gmail.com



Please note that there is no quid-pro-quo for donations. We are not permitted to, nor do we wish to accept payment in exchange for working on or prioritizing certain features.
