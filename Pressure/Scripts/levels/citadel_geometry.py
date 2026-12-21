"""Citadel construction details, in metres. Each batch is one saved static ISM component."""
from collections import defaultdict
from math import cos, radians, sin
from level_kit import Arena


class Masonry(Arena):
    def __init__(self):
        super().__init__("Citadel",136,112,13)
        self.parts.pop(0)  # Replace the solid floor with the excavated basin.
        self.pitch, self.gaps, self.shafts, self.chains = {}, [], [], []
        self.approaches = []
        self.hazard = (0, 0, -8, 5, 5)

    def anchor(self,x,y,z,approach):
        self.approaches.append(approach)
        super().anchor(x,y,z,approach)

    def slab(self,x,y,top,w,d,mat="deck",thickness=.8):
        self.box(x,y,top-thickness,w,d,thickness,mat)

    def beam(self,x,y,z,length,width,thick,yaw,pitch,mat):
        """A beam rotated about its centre in a vertical plane."""
        self.pitch[len(self.parts)] = pitch
        self.box(x,y,z-thick/2,length,width,thick,mat,yaw)

    def pier(self,x,y,z,h,r=1.35):
        self.column(x,y,z,2*r,h,"cover")
        for base,diam,depth,mat in [(0,2.65,.65,"iron"),(.65,2.3,.3,"rim"),
                                    (h-.9,2.3,.32,"rim"),(h-.58,2.6,.58,"iron")]:
            self.column(x,y,z+base,diam*r,depth,mat)

    def arch(self,x,y,z,span,spring,yaw=0):
        """Five-piece segmented arch carried on engaged piers."""
        c,s = cos(radians(yaw)),sin(radians(yaw))
        radius = span/2
        for side in (-1,1):
            self.pier(x+side*c*radius,y+side*s*radius,z,spring,1.12)
        for k in range(-2,3):
            angle = radians(k*36)
            self.beam(x+radius*sin(angle)*c,y+radius*sin(angle)*s,z+spring+radius*cos(angle),
                      radius*.66,2.2 if k else 2.8,1.3 if k else 1.9,yaw,-36*k,"wall" if k else "rim")

    def stairs(self,x,y,z,yaw,width=5):
        """Sixteen 25 cm risers, 50 cm treads. Centre of the lower threshold."""
        c,s = cos(radians(yaw)),sin(radians(yaw))
        for i in range(16):
            self.box(x+(.25+i/2)*c,y+(.25+i/2)*s,z,.5,width,(i+1)/4,"deck",yaw)
        for j in (-1,1):
            self.beam(x+4*c-j*width/2*s,y+4*s+j*width/2*c,z+2.15,8.94,.24,.24,yaw,26.565,"climb")

    def ramp(self,x,y,z,yaw,width=6):
        # Local -Y is the rising direction.
        self.box(x,y,z,width,10,4,"deck",yaw+90,"Ramp")

    def shaft(self,x,y):
        # 2.7 m between faces. A 6.4 m/s bounce crosses in .316 s.
        self.shafts.append((x,y))
        for s in (-1,1):
            self.box(x+s*2.35,y,0,2,6,5,"cover")
            for i in range(5):
                self.box(x+s*1.34,y,i+.45,.04,2,.11,"climb")

    def chain(self,x,y,z,yaw):
        """Two successive catches. 1.5 m/s forward by the time head rises 4 m."""
        self.bar(x,y,z,yaw)
        # After the .35 s regrab delay, head is ~3 m above the first bar.
        dx,dy = cos(radians(yaw)),sin(radians(yaw))
        self.bars.append((x+.83*dx,y+.83*dy,z+7.15,yaw))
        self.chains.append(len(self.bars)-1)
        for j in (-2,2):
            self.column(x+.83*dx-j*dy,y+.83*dy+j*dx,z,.1,7.15,"rail")

    @staticmethod
    def parents(u, folder, grid, glow):
        # Both template parents lack the ISM usage flag. Keep changes map-local.
        lib = u.EditorAssetLibrary
        result = []
        for src,kind in [(grid,"Grid"),(glow,"Signal")]:
            path = folder+"/M_Citadel_"+kind
            if not lib.does_asset_exist(path):
                m = lib.duplicate_asset(src.get_path_name().split(".")[0],path)
            else:
                m = u.load_asset(path)
            if not m.get_editor_property("used_with_instanced_static_meshes"):
                m.set_editor_property("used_with_instanced_static_meshes",True)
                m.set_editor_property("used_with_nanite",True)
                if not lib.save_loaded_asset(m):
                    raise RuntimeError(path)
            result.append(u.load_asset(path))
        return result

    def instances(self,u,spawn,meshes,materials):
        batches = defaultdict(list)
        for i,(x,y,z,w,d,h,key,yaw,shape) in enumerate(self.parts):
            pitch = self.pitch.get(i,0)
            if shape != "Cylinder":
                c,s = cos(radians(yaw)),sin(radians(yaw))
                cp,sp = cos(radians(pitch)),sin(radians(pitch))
                ax = w*cp-h*sp
                x,y,z = x-(ax*c-d*s)/2,y-(ax*s+d*c)/2,z+(h-w*sp-h*cp)/2
            rot = u.Rotator(yaw=yaw,pitch=pitch)
            batches[key,shape].append(u.Transform(location=u.Vector(x*100,y*100,z*100),
                                                 rotation=rot,scale=u.Vector(w,d,h)))
        system = u.get_engine_subsystem(u.SubobjectDataSubsystem)
        for (key,shape),items in batches.items():
            actor = spawn(u.Actor,key+"_"+shape,0,0,0)
            owner = system.k2_gather_subobject_data_for_instance(actor)[0]
            handle,why = system.add_new_subobject(u.AddNewSubobjectParams(
                parent_handle=owner,new_class=u.InstancedStaticMeshComponent))
            if not u.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
                raise RuntimeError(str(why))
            mesh = actor.get_component_by_class(u.InstancedStaticMeshComponent)
            mesh.set_mobility(u.ComponentMobility.STATIC)
            mesh.set_static_mesh(meshes[shape])
            mesh.set_material(0,materials[key])
            decorative = key in ("launch","rail","brass","climb","danger","prize")
            mesh.set_collision_profile_name("NoCollision" if decorative else "BlockAll")
            mesh.set_editor_property("cast_shadow",not decorative and key!="bound")
            if key=="bound":
                actor.set_actor_hidden_in_game(True)
                mesh.set_visibility(False)
            mesh.add_instances(items,False,True)
            assert mesh.get_instance_count()==len(items)
        x,y,z,w,d = self.hazard
        pain = spawn(u.PainCausingVolume,"Hot bearings",x,y,z+.75)
        pain.set_actor_scale3d(u.Vector(w/2,d/2,.9))
        pain.set_editor_property("damage_per_sec",24.)
        pain.set_editor_property("pain_interval",.5)
        u.log(f"CITADEL {len(self.parts)} pieces in {len(batches)} batches")
