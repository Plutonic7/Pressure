// Run with Node and Playwright on the design worktree. No game or network required.
// The same seeded round 5c paths drive both the live prototype and these atlases.
const {chromium}=require('playwright'), fs=require('fs'), path=require('path'), {pathToFileURL}=require('url');
const project=path.resolve(__dirname,'../../..');
const mock=path.resolve(project,'../design/ux/hud-mockups/round5');
const png=file=>'data:image/png;base64,'+fs.readFileSync(file).toString('base64');
(async()=>{
 const browser=await chromium.launch({channel:'msedge',headless:true,args:['--disable-gpu','--disable-background-networking']});
 try{
  const page=await browser.newPage({offline:true});
  await page.goto(pathToFileURL(path.resolve(mock,'../round6/rupture.html')).href+'#fight');
  await page.waitForSelector('body[data-ready]');
  await save('Edge',()=>dangerMask([255,255,255]).toDataURL().split(',')[1]);
  if(process.argv.includes('--edge'))return;
  await page.goto(pathToFileURL(path.resolve(mock,'../round6/rupture.html')).href+'#fight');
  await page.waitForSelector('body[data-ready]');
  const files=['AssaultRifle','Shotgun','Knives','LightningGun','ChainWhip','FlameArm','TrickCleaver'];
  const icons=files.map(key=>png(path.join(project,'Content/Pressure/UI/LoadoutIcons',key+'.png')));
  await page.evaluate(async ([valve,icons,death])=>{
    await load("death",death);
    await load('valve',valve);
    await Promise.all(icons.map((url,i)=>load('icon'+i,url)));
    window.sheet=(w,h,draw)=>{
      const img=buffer(w,h);using(img,draw);
      return img.toDataURL().split(',')[1]
    }
  },[png(path.join(mock,'valve.png')),icons,png(path.join(mock,'death.png'))]);
  async function save(name,draw){
    const data=await page.evaluate(draw);
    fs.writeFileSync(path.join(__dirname,'T_Gauge'+name+'.png'),Buffer.from(data,'base64'));
    console.log(name,Math.floor(data.length*.75))
  }
  // Bake each pixel's first half-coverage along the approved paths, in hundredths
  // of one pressure point. The mask never mixes two poses. R is high, G is low.
  await save('Glass',()=>sheet(896,928,()=>{
    panes=false;
    at(160,760,()=>{buildValvePlate(7);extensions(10)});
    window.full=c.getImageData(0,0,896,928).data
  }));
  await save('Reach',()=>sheet(896,928,()=>{
    const out=c.createImageData(896,928),mask=out.data;
    const work=buffer(896,928);
    work.getContext('2d',{willReadFrequently:true});
    using(work,()=>{
      // Sample extensions separately to avoid re-rasterizing the entire dial.
      for(let k=1;k<=2000;k++){
        const outer=k>1400,x=outer?0:12,y=outer?0:425,w=outer?896:492,h=outer?928:496;
        c.clearRect(x,y,w,h);
        at(160,760,()=>outer?extensions(k/200):buildValvePlate(k/200));
        const frame=c.getImageData(x,y,w,h).data;
        for(let j=0;j<h;j++)for(let i=0;i<w;i++){
          const p=((y+j)*896+x+i)*4;
          if(mask[p+3]||!full[p+3]||frame[(j*w+i)*4+3]*2<full[p+3])continue;
          const g=k*5;
          mask[p]=g>>8;mask[p+1]=g&255;mask[p+3]=255
        }
      }
    });
    // Pad one texel around ink. Nearest sampling of arrival time stays independent
    // from bilinear sampling of the antialiased silver stroke at fractional scale.
    const copy=mask.slice();
    for(let p=0;p<mask.length;p+=4){
      if(copy[p+3])continue;
      for(let d of [-4,4,-3584,3584,-3588,3588,-3580,3580]){
        if(copy[p+d+3]){mask[p]=copy[p+d];mask[p+1]=copy[p+d+1];break}
      }
      mask[p+3]=255
    }
    c.putImageData(out,0,0)
  }));
  await save('Panes',()=>sheet(960,960,()=>{
    for(let i=0;i<7;i++)c.drawImage(valveTint(i+1),i%3*320,Math.floor(i/3)*320)
  }));
  // deathArt() fills 1664 x 672 at 1080p; bake at 2x. bake_gauge.py does the same without Node.
  await save('Title',()=>{deathRes=2;panes=true;try{return sheet(3328,1344,()=>at(1664,672,deathArt,0,2))}finally{deathRes=1}});
  await save('Panel',()=>sheet(1024,1024,()=>{
    at(128,128,()=>{
      c.shadowBlur=12;c.shadowColor='#040819';c.drawImage(images.valve,-121,-121,242,242);c.shadowBlur=0;
      flare(-42,-59,39,false)
    });
    // ASCII glyphs from the approved Grenze labels. Save the real text advances.
    window.advances=[];
    c.font='610 25px Grenze';
    for(let i=0;i<95;i++){
      const ch=String.fromCharCode(i+32);
      advances.push(Math.round(c.measureText(ch).width*10));
      text(ch,276+i%19*40,20+Math.floor(i/19)*40,25,'center',32,bone,0)
    }
    // Rail borders, empty wells and the two shades of fill. Local origin (0,-40).
    for(let i=0;i<2;i++)at(0,296+i*80,()=>{
      rail(76,-27,393,15,i,14);
      rail(64,1,195,22,i,1,true);
      rail(281,4,100,11,i,1);
      rail(403,4,92,11,i,1)
    });
    for(let i=0;i<4;i++){
      const held=!!(i%2),lit=i>1,w=held?82:32;
      at(620+i%2*216,296+Math.floor(i/2)*80,()=>{
        if(lit)halo(1,0,50,'#f60031',.62);
        slant(-w,-23,2*w,44,grad(0,-23,0,21,held?'#6c8098d1':'#263c54bd','#070916ed','#020612b7'),9);
        line(-w,21,w,21,lit?'#ff405e':held?bone:steel,lit?3:held?2:1);
        line(w,21,w+9,-23,coal,2.5);line(w+1,21,w+10,-23,steel,1);
        if(lit){
          for(let k=0;k<2;k++)line(w-19+k*7,-16,w-12+k*7,-26,bone,2.4);
          flare(11,19,29,true)
        }
        if(held)polygon([[-6,-32],[0,-24],[6,-32]],bone,coal,1.5)
      })
    }
    at(964,280,()=>{
      c.strokeStyle=steel;c.lineWidth=2;c.beginPath();c.arc(4,-3,6,Math.PI,tau);c.stroke();
      rect(-5,-3,18,13,steel);rect(3,1,2,5,coal)
    });
    line(985,280,1007,280,steel,2);line(996,269,996,291,steel,2);
    polygon([[950,316],[966,312],[966,320]],bone);
    for(let i=0;i<=100;i++){
      at(36+i%12*72,448+Math.floor(i/12)*64,()=>{
        engraved(String(i),0,-4,i===100?30:36,57);
        engraved('%',0,22,16,15)
      })
    }
    at(790,976,brokenFace);
    for(let i=0;i<7;i++){
      at(944,456+i*80,()=>{
        c.shadowBlur=4;c.shadowColor=coal;c.drawImage(images['icon'+i],-52,-28,108,57)
      })
    }
  }));
  console.log('Glyph advances in tenths of a pixel:',(await page.evaluate(()=>advances)).join(', '))
 } finally {await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
