"""Run with -game -RenderOffscreen -ExecCmds="py <absolute path>" on one Lvl_Proto map.
Takes player views and an aerial, then measures unsteered landings in the live game.
"""
import importlib
import math
import os
import sys
import traceback
import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


def check():
    while True:
        for world in u.ObjectIterator(u.World):
            if world.get_name().startswith("Lvl_Proto_"):
                pc = u.GameplayStatics.get_player_controller(world, 0)
                if pc and pc.get_controlled_pawn():
                    break
        else:
            yield
            continue
        break
    name = world.get_name()[10:]
    arena = importlib.import_module("build_level_"+name.lower()).layout()
    out = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()), "LevelProtos", name)
    os.makedirs(out, exist_ok=True)
    pawn = pc.get_controlled_pawn()

    def run(command):
        u.SystemLibrary.execute_console_command(world, command, pc)

    run("t.MaxFPS 45")
    run("r.ScreenPercentage 100")
    for _ in range(120):
        yield
    starts = u.GameplayStatics.get_all_actors_of_class(world, u.PlayerStart)
    u.log(f"PROTO {name} {len(starts)} starts {pawn.get_name()}")
    assert len(starts) == len(arena.starts)
    if hasattr(arena,"shafts"):
        def eye(point):
            return u.Vector(point[0]*100,point[1]*100,point[2]*100+160)

        def obstructed(a,b):
            return bool(u.SystemLibrary.line_trace_single(world,a,b,
                u.TraceTypeQuery.ECC_VISIBILITY,False,[pawn],u.DrawDebugTrace.NONE,True))

        for i,(src,dst) in enumerate(zip(arena.lap,arena.lap[1:])):
            a,b = u.Vector(*src,1)*100,u.Vector(*dst,1)*100
            clear = not u.SystemLibrary.capsule_trace_single(world,a,b,34,96,
                u.TraceTypeQuery.ECC_VISIBILITY,False,[pawn],u.DrawDebugTrace.NONE,True)
            n = math.ceil(math.dist(src,dst)*2)
            solid = all(obstructed(a+(b-a)*(k/n),a+(b-a)*(k/n)-u.Vector(0,0,110))
                        for k in range(n+1))
            u.log(f"PROTO lap {i+1} pass={clear and solid} {src} to {dst}")

        for idx, (point,source) in enumerate(zip(arena.anchors,arena.approaches)):
            a,b = eye(source),u.Vector(*point)*100
            free = not obstructed(a,b-(b-a)*(.85*100/(b-a).length()))
            u.log(f"PROTO anchor {idx+1} pass={free and obstructed(a,b)} {source} to {point}")
        for i, start in enumerate(arena.starts):
            for j in range(i):
                a,b = eye(start),eye(arena.starts[j])
                axis = u.Vector(a.y-b.y,b.x-a.x,0)*(32/(a-b).length())
                blocked = all(obstructed(a+axis*s,b+axis*t) for s in (-1,0,1) for t in (-1,0,1))
                u.log(f"PROTO sight {j+1}-{i+1} pass={blocked}")
    for title, (x,y,z,yaw,pitch) in arena.views.items():
        rot = u.Rotator(yaw=yaw, pitch=pitch)
        if title == "overview":
            camera = u.GameplayStatics.get_actor_of_class(world, u.CameraActor)
            camera.set_actor_location_and_rotation(u.Vector(x*100,y*100,z*100),rot,False,True)
            run("showhud")
            pc.set_view_target_with_blend(camera)
        else:
            pawn.set_actor_location(u.Vector(x*100,y*100,z*100+100), False, True)
            pc.set_control_rotation(rot)
        for _ in range(75):
            yield
        u.log(f"PROTO {title} {pawn.get_actor_location()}")
        run("Shot -nosuffix filename="+os.path.join(out,title+".png").replace(os.sep,"/"))
        for _ in range(12):
            yield

    move = pawn.get_movement_component()
    for i, start in enumerate(starts):
        move.stop_movement_immediately()
        pos = start.get_actor_location()
        pawn.set_actor_location(pos, False, True)
        for _ in range(18):
            yield
        ok = move.is_moving_on_ground() and (pawn.get_actor_location()-pos).length() < 8
        u.log(f"PROTO start {i+1} pass={ok}")
    for i, ((x,y,z), (a,b,h), _) in enumerate(arena.pads):
        move.stop_movement_immediately()
        pawn.set_actor_location(u.Vector(x*100,y*100,z*100+104), False, True)
        peak = z
        time = u.GameplayStatics.get_time_seconds(world)
        while u.GameplayStatics.get_time_seconds(world)-time < 2.4:
            yield
            pos = pawn.get_actor_location()
            feet = (pos.z-96)/100
            peak = max(peak, feet)
            if peak > z+4.8 and move.is_moving_on_ground():
                break
        error = math.hypot(pos.x/100-a,pos.y/100-b)
        ok = error < 1.6 and abs(feet-h) < .15 and move.is_moving_on_ground()
        u.log(f"PROTO pad {i+1} pass={ok} rise={peak-z:.2f} error={error:.2f} feet={feet:.2f} {pos}")
        for _ in range(5):
            yield
    for i, (x,y,z,yaw) in enumerate(arena.bars):
        if i in getattr(arena,"chains",[]):
            continue
        pc.set_control_rotation(u.Rotator(yaw=yaw))
        move.set_movement_mode(u.MovementMode.MOVE_FALLING)
        move.stop_movement_immediately()
        pawn.set_actor_location(u.Vector(x*100,y*100,(z-3.15)*100+100), False, True)
        for _ in range(18):
            yield
        pawn.jump()
        for _ in range(26):
            yield
        pawn.stop_jumping()
        u.log(f"PROTO bar {i+1} pass={move.is_on_monkey_bar()} {pawn.get_actor_location()}")
        pawn.jump()
        if i+1 in getattr(arena,"chains",[]):
            for _ in range(28):
                yield
            pawn.stop_jumping()
            ok = move.is_on_monkey_bar() and pawn.get_actor_location().z > (z+2)*100
            u.log(f"PROTO bar {i+2} chain pass={ok} {pawn.get_actor_location()}")
            pawn.jump()
        for _ in range(100):
            yield
        pawn.stop_jumping()
    if hasattr(arena,"shafts"):
        yield from movement_checks(arena,pc,pawn,move)
    run("quit")


def movement_checks(arena,pc,pawn,move):
    def position(x,y,z,yaw=0):
        move.stop_movement_immediately()
        pawn.set_actor_location(u.Vector(x*100,y*100,z*100+100),False,True)
        pc.set_control_rotation(u.Rotator(yaw=yaw))
        for _ in range(22):
            yield

    for x,y in arena.shafts:
        yield from position(x-1,y,0)
        pawn.jump()
        for _ in range(20):
            yield
        pawn.stop_jumping()
        for _ in range(6):
            yield
        peak = 0
        for _ in range(8):
            pawn.jump()
            yield
            pawn.stop_jumping()
            for _ in range(14):
                yield
                peak = max(peak,pawn.get_actor_location().z/100-.96)
            if peak>5:
                break
        u.log(f"PROTO shaft {x} pass={peak>5} peak={peak:.2f}")
    x,y,z,_,_ = arena.hazard
    before = pawn.get_pressure()
    yield from position(x,y,z)
    u.log(f"PROTO hazard pass={pawn.get_pressure()>before} {before} to {pawn.get_pressure()}")
    for a,b in arena.gaps:
        dx,dy = b[0]-a[0], b[1]-a[1]
        distance = math.hypot(dx,dy)
        yield from position(*a,math.degrees(math.atan2(dy,dx)))
        pawn.jump()
        yield
        pawn.stop_jumping()
        # RequestDash isn't reflected. Reproduce its 12 m/s horizontal burst in flight.
        move.set_editor_property("velocity",u.Vector(1200*dx/distance,1200*dy/distance,pawn.get_velocity().z))
        for _ in range(54):
            yield
            if move.is_moving_on_ground():
                break
        p = pawn.get_actor_location()
        along = ((p.x/100-a[0])*dx+(p.y/100-a[1])*dy)/distance
        ok = along>distance-1 and abs(p.z/100-.96-b[2])<.1 and move.is_moving_on_ground()
        u.log(f"PROTO gap {a} pass={ok} range={along:.2f}")


sequence = check()


def tick(dt):
    try:
        next(sequence)
    except StopIteration:
        u.unregister_slate_post_tick_callback(handle)
    except Exception:
        u.log_error(traceback.format_exc())
        u.unregister_slate_post_tick_callback(handle)
        for game in u.ObjectIterator(u.World):
            if game.get_name().startswith("Lvl_Proto_"):
                u.SystemLibrary.execute_console_command(game, "quit")


handle = u.register_slate_post_tick_callback(tick)
