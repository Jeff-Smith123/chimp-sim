"""Write the private, offline review page. The browser loads ungraded game PNGs.
Keep the page inside RiverStudy so the local reference photos stay separate.
"""
import json
from html import escape
from pathlib import Path

root=Path(__file__).resolve().parents[1]/'build/RiverStudy'
folder=root/'Showcase'
folder.mkdir(exist_ok=True)
refs=root/'ReferenceKibale'


def image(run,frame):
    location='WindowsEditor' if run.startswith('Check') else 'Windows'
    return root/run/'Saved/Screenshots'/location/(frame+'.png')


def relative(path):
    if not path.is_file() or path.stat().st_size==0:
        raise FileNotFoundError(path)
    return '../'+path.relative_to(root).as_posix()


def photo(name,title,credit,source,licence='4.0'):
    return dict(src=relative(refs/(name+'.jpg')),title=title,credit=credit,url=source,licence=licence)


def ref(name,title):
    table='forest_credits.json' if name.startswith('Wood') else 'credits.json'
    spec=json.loads((refs/table).read_text(encoding='utf-8-sig'))[int(name.lstrip('WoodRef'))]
    return photo(name,title,spec['Author'],spec['Link'],spec['License'].split()[-1])


walk=photo('KibaleWalk','Walking male at Kibale','© Giles Laurent, gileslaurent.com',
           'https://commons.wikimedia.org/wiki/File:016_Alpha_male_chimpanzee_walking_at_Kibale_forest_National_Park_Photo_by_Giles_Laurent.jpg')
portrait=photo('KibaleChimp','Face and grip','Charles J. Sharp',
               'https://commons.wikimedia.org/wiki/File:Common_chimpanzee_(Pan_troglodytes_schweinfurthii)_Kibale.jpg')
path=ref('Wood1','Kibale footpath')
floor=ref('Ref0','Litter and rich soil')
trunk=ref('Ref7','Layered bark and bracket fungi')
views=[
    ('Patch00','Fig clearing',walk), ('Patch09','Play camera',path),
    ('Patch06','Coat',portrait), ('Patch02','Buttresses',trunk),
    ('Patch03','Trail',path), ('Patch04','Forest floor',floor),
    ('Patch05','Root detail',trunk), ('Patch08','Climbers',trunk)
]
stages=[
    ('CheckPreFig','Original view','First UE 5.9 capture after conversion. Look for the near-black roots and the leaves crossing the chest.'),
    ('CheckPlotA','Geometry','The first full set of buttresses, woody climbers and fruit. Unreal substituted grey for two leaf materials in this test.'),
    ('CheckPlotB','Coat and exposure','The voxel materials now render. Finer hairs catch light around the brow and elbows. The old log still obscures the fruit.'),
    ('CheckPlotC','Ground detail','The log moves to the margin. The path now has curled leaves, lighter worn soil and scattered figs near the roots.'),
    ('CheckPlotE','Foliage and eyes','The saplings now carry leaves. Shorter hair follows the inner arms, and the relaxed eyes and slight head tilt are visible at 135 mm.'),
    ('CheckPlotF','Daylight test','The stronger sun and sky reveal a problem in this pass. The older fog is dense enough to hide the face and wash out the trees.'),
    ('CheckPlotG','Side light','A low sun lights the side of the coat. Thinner mist separates the trees. Ferns, small climbing plants and patches of moss break up the bark.'),
]
# Additional completed passes can be listed with a label and observation.
extra=folder/'passes.json'
if extra.is_file():
    known={s[0] for s in stages}
    stages.extend(s for s in json.loads(extra.read_text(encoding='utf-8-sig')) if s[0] not in known)
passes=[]
for run,title,detail in stages:
    if image(run,'Patch09').is_file():
        passes.append(dict(title=title,note=detail,images=[relative(image(run,k)) for k,_,_ in views]))
        latest=run
assert passes
features=[]
for run,shot,title in [
    (latest,'Patch10','Through the saplings'),(latest,'Patch11','Figs beneath the tree'),
    (latest,'Patch12','Brackets on the trunk'),(latest,'Patch14','Epiphytes'),
    (latest,'Patch15','A lower viewpoint'),(latest,'Patch01','The clearing'),
    ('FinalPatchFemale','Patch10','At the fig · female'),('FinalPatchYoung','Patch10','At the fig · juvenile'),
    ('FinalFaces','Portrait02','Adult male'),('FinalFaces','Portrait08','Adult female'),('FinalFaces','Portrait14','Juvenile'),
    ('FinalForest','Forest01','The riverbank in UE 5.9'),('FinalForest','Forest19','Reflections on the river'),
    ('FinalGrips','Grip02','Holding on to the trunk'),('FinalGrips','Grip03','A foot in contact'),
    ('FinalWater','Coat0_528','Wet guard hairs'),('FinalWater','Coat0_573','After drying'),
    ('CharacterStudy','Western0_3','Earlier face'),
    ('BeforeHigh','Forest01','Earlier riverbank'),
    ('Trees8','Forest01','Rebuilt bank in UE 5.3'),
    ('CheckAngles1','Patch03','A low sun across the trail'),
    ('CheckAngles1','Patch30','An opening in the canopy'),
    ('CheckAngles1','Patch42','Direct light on the face'),
    ('CheckWeather1','Patch03','Extra mist under the canopy'),
    ('CheckWeather1','Patch09','Sun from the left'),
    ('CheckWeather1','Patch29','Sun on the face')]:
    f=image(run,shot)
    if f.is_file():
        features.append((title,relative(f)))
thumbnails=''.join('<a href="'+p+'"><img loading="lazy" src="'+p+'" alt="'+escape(t)+'"><span>'+escape(t)+'</span></a>' for t,p in features)
studio=''
for key,title in [('ChimpFamily','Blender · the three characters'),('Sculpt3','Blender · face, body, hand and foot')]:
    if (folder/(key+'.jpg')).is_file():
        studio+=f'<a href="{key}.jpg"><img loading="lazy" src="{key}.jpg" alt="{title}">{title}</a>'
movie=folder/'Primal.mp4'
film='<h2>In motion</h2><video controls muted playsinline preload="metadata" src="Primal.mp4"></video>' if movie.is_file() else ''
data=json.dumps(dict(passes=passes,views=[dict(title=t,ref=p) for _,t,p in views]),ensure_ascii=False).replace('</','<\\/')
template=Path(__file__).with_name('fieldbook.html').read_text(encoding='utf-8')
out=template.replace('[[DATA]]',data).replace('[[FRAMES]]',thumbnails).replace('[[FILM]]',film).replace('[[STUDIO]]',studio)
(folder/'index.html').write_text(out,encoding='utf-8')
test=Path(__file__).with_name('first_look.html').read_text(encoding='utf-8')
test=test.replace('[[PHOTO]]',walk['src']).replace('[[SOURCE]]',walk['url'])
close=image(latest,'Patch10')
use_close=close.is_file()
test=test.replace('[[FRAME]]',relative(close) if use_close else passes[-1]['images'][0])
test=test.replace('[[POSITION]]','49' if use_close else '27')
(folder/'first-look.html').write_text(test,encoding='utf-8')
print('Review ready',len(passes),'passes,',len(views),'compositions,',len(features),'stills')
