// Run with Node and Playwright on the design worktree. No game or network required.
// Bakes the approved round 6 combo meter (design/ux/hud-mockups/round6) into the sheets PressureHUDCombo.cpp draws from.
const {chromium}=require('playwright'), fs=require('fs'), path=require('path'), {pathToFileURL}=require('url');
const mock=path.resolve(__dirname,'../../../../design/ux/hud-mockups/round6/rupture.html');
(async()=>{
 const browser=await chromium.launch({channel:'msedge',headless:true,args:['--disable-gpu','--disable-background-networking',
  '--allow-file-access-from-files']});
 try{
  const page=await browser.newPage({offline:true});
  await page.goto(pathToFileURL(mock).href+'#fight');
  await page.waitForSelector('body[data-ready]');
  await page.evaluate(()=>{
    sceneW=1920;
    window.sheet=(w,h,draw)=>{
      const img=buffer(w,h);using(img,draw);
      return img.toDataURL().split(',')[1]
    };
    // Letter cells: D C B A S along the top, SS and SSS below.
    window.cells=draw=>sheet(2048,1024,()=>{
      for(let id=0;id<7;id++)at(id<5?id*384:(id-5)*832,id<5?0:512,()=>draw(id,id<5?384:832))
    })
  });
  async function save(name,draw,arg){
    const data=await page.evaluate(draw,arg);
    fs.writeFileSync(path.join(__dirname,'T_Combo'+name+'.png'),Buffer.from(data,'base64'));
    console.log(name,Math.floor(data.length*.75))
  }
  // Empty steel, and the lit metal inside it. The fill line between them is drawn by M_ComboLetter.
  await save('Steel',()=>cells((id,w)=>{
    c.shadowColor='#01051a';c.shadowOffsetY=5;c.shadowBlur=7;
    c.drawImage(emblem(id,0,0,0,false),0,0,w,512,0,0,w,512)
  }));
  await save('Core',()=>cells((id,w)=>c.drawImage(images[grades[id]+'-core'],0,0)));
  // Cracks, hollow and panes, already faded at the screen edge and above the feed. The loose shards move, so they stay out.
  for(let id=0;id<7;id++)await save('Glass'+id,id=>{
    debris=()=>{};
    const keep=c;c=buffer(1920,1080).getContext('2d');
    haloGlass(id,2,0,false);c=keep;
    return stamp.toDataURL().split(',')[1]
  },id);
  // Rank titles at twice the 1080p design size, each centred in its cell.
  await save('Words',()=>sheet(1024,1024,()=>{
    for(let id=0;id<7;id++){
      const wide=id>4,x=id<4?256+id%2*512:wide?512:256,y=100+200*(id<4?id>>1:id-2);
      at(x,y,()=>{c.translate(-geometry(id).x,id<5?-268:-257);wordmark(id)},0,2)
    }
  }));
  await save('Parts',()=>sheet(1024,512,()=>{
    // ASCII in the feed face. Save the real text advances.
    window.advances=[];c.font='610 40px Grenze';
    for(let i=0;i<95;i++){
      const ch=String.fromCharCode(i+32);
      c.font='610 40px Grenze';advances.push(Math.round(c.measureText(ch).width*10));
      text(ch,32+i%16*64,28+Math.floor(i/16)*56,40,'center',60,null,0)
    }
    // Cool and hot shards, the tip flare, and a white block for lines.
    for(let i=0;i<2;i++)at(i*48,344,()=>shard(12,28,0,7.36,32,!!i),0,2);
    at(160,408,()=>flare(0,0,39,false),0,1.25);
    rect(240,344,32,32,'#fff')
  }));
  console.log('Glyph advances in tenths of a pixel at 40 px:',(await page.evaluate(()=>advances)).join(', '));
  console.log('Letter boxes:',JSON.stringify(await page.evaluate(()=>grades.map((_,i)=>{const g=geometry(i);return ['w','h','dx','dy','rx','ry'].map(k=>+g[k].toFixed(2))}))))
 } finally {await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
