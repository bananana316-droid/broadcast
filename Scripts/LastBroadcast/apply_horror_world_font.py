"""Apply the engine's monospaced Droid Sans font to world-space map labels."""
import unreal as u

MAP = '/Game/LastBroadcast/Maps/L_LastBroadcast'
FONT = '/Engine/EngineFonts/DroidSansMono'

world_font = u.load_asset(FONT)
if not world_font:
    raise RuntimeError('Could not load engine font: ' + FONT)

levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
if not levels.load_level(MAP):
    raise RuntimeError('Could not load level: ' + MAP)

updated = 0
for actor in actors.get_all_level_actors():
    if isinstance(actor, u.TextRenderActor):
        actor.text_render.set_font(world_font)
        updated += 1

if updated == 0:
    raise RuntimeError('No world-space text actors found in the level')
if not u.EditorLoadingAndSavingUtils.save_current_level():
    raise RuntimeError('Could not save the updated level')

print('Applied DroidSansMono to %d world-space labels in %s' % (updated, MAP))
