"""Fetch only the project's selected Poly Haven CC0 maps. Validate every download."""
from pathlib import Path
import hashlib, json, urllib.request, concurrent.futures, time
root=Path(__file__).resolve().parents[1]/'assets/forest'
root.mkdir(exist_ok=True,parents=True)
surfaces='brown_mud_leaves_01 forest_ground_04 forest_leaves_03 mossy_rock bark_brown_02 river_small_rocks lichen_rock moss_wood'.split()
surfaces.extend(['dry_decay_leaves','red_dirt_mud_01'])
plants='fern_02 shrub_02 shrub_03 shrub_04 grass_medium_01 island_tree_01'.split()
scans=['rock_moss_set_01','dead_tree_trunk_02','tree_stump_01',
       'rock_moss_set_02','root_cluster_01','dry_branches_medium_01','rock_face_02']
leaf_scans=['fern_02','shrub_sorrel_01','nettle_plant','periwinkle_plant']
# Trees and saplings use the reduced geometry in assets/trees. Only their
# maps are needed here: colour, DirectX normals and packed AO, roughness.
wood={'tree_small_02':('','branch_','leaves_'),'island_tree_01':('','branches_','leaves_'),
      'jacaranda_tree':('trunk_','branches_','leaves_'),'pachira_aquatica_01':('bark_','leaves_'),
      'calathea_orbifolia_01':('',),'anthurium_botany_01':('',),'shrub_01':('',)}
barks=['bark_platanus','eucalyptus_bark','chinese_hackberry_bark']
def tree_maps(key,d):
    """(file name, manifest entry) for each map of a tree or bark."""
    lower={k.lower():v for k,v in d.items()}
    for part in wood.get(key,('',)):
        names={'diff':part+'diff' if part else 'diffuse','nor_dx':part+'nor_dx','arm':part+'arm'}
        if part=='leaves_' or key in ('calathea_orbifolia_01','anthurium_botany_01','shrub_01'): names['alpha']=part+'alpha'
        for short,name in names.items():
            yield f'{key}/{part}{short}_2k.jpg',lower[name]['2k']['jpg']
def read(url):
    if not url.startswith(('https://api.polyhaven.com/','https://dl.polyhaven.org/')):
        raise ValueError('Unexpected Poly Haven download host')
    req=urllib.request.Request(url,headers={'User-Agent':'PrimalLocal/1.0 (private Unreal simulation)'})
    return urllib.request.urlopen(req,timeout=55).read()
def task(key):
    manifest=root/(key+'.json')
    if not manifest.exists(): manifest.write_bytes(read('https://api.polyhaven.com/files/'+key))
    d=json.loads(manifest.read_bytes())
    if key in wood or key in barks:
        for name,item in tree_maps(key,d):
            path=root/name
            path.parent.mkdir(exist_ok=True)
            if path.exists() and hashlib.md5(path.read_bytes()).hexdigest()==item['md5']: continue
            data=read(item['url'])
            if hashlib.md5(data).hexdigest()!=item['md5']: raise ValueError(name)
            path.write_bytes(data)
            print(name,len(data),flush=True)
        # The leaf atlas also crops single leaves out of the 1k sheets.
        if key not in plants: return
    if key in scans or key in leaf_scans:
        model=d['gltf']['2k']['gltf']
        folder=root/key
        files=[(key+'.gltf',model),*model['include'].items()]
        if key in leaf_scans:
            # The glTF diffuse is JPEG. Get the matching cutout separately.
            mask=d['opacity' if key=='periwinkle_plant' else 'Alpha']['2k']['jpg']
            files.append(('textures/'+key+'_alpha_2k.jpg',mask))
        for name,item in files:
            path=(folder/name).resolve()
            if not path.is_relative_to(folder.resolve()):
                raise ValueError(name)
            path.parent.mkdir(exist_ok=True,parents=True)
            if path.exists() and hashlib.md5(path.read_bytes()).hexdigest()==item['md5']:continue
            data=read(item['url'])
            if hashlib.md5(data).hexdigest()!=item['md5']:raise ValueError(name)
            path.write_bytes(data)
            print(name,len(data),flush=True)
        if key not in plants: return
    maps=['Diffuse','nor_dx'] if key in surfaces else ['Diffuse','Alpha']
    if key in ('forest_ground_04','lichen_rock','moss_wood'): maps=['Diffuse']
    if 'leaves_alpha' in d: maps=['leaves_diff','leaves_alpha']
    for m in maps:
        for res in (['2k','1k'] if key in surfaces else ['1k','2k']):
            entry=d[m].get(res,{}).get('jpg')
            if entry is None: continue
            filename=root/(key+'_'+m+'.jpg')
            data=filename.read_bytes() if filename.exists() else b''
            try:
                if hashlib.md5(data).hexdigest()!=entry['md5']: data=read(entry['url'])
                if hashlib.md5(data).hexdigest()!=entry['md5']: raise ValueError(filename)
                filename.write_bytes(data)
                print(filename.name,res,len(data),flush=True)
                break
            except Exception as e: print('retry',key,m,e,flush=True)
        else: raise ValueError(key)
    time.sleep(.3)
if __name__=='__main__':
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(task,dict.fromkeys(surfaces+plants+scans+leaf_scans+list(wood)+barks)))

