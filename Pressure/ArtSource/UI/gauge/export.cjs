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
  await page.goto(pathToFileURL(path.join(mock,'rupture.html')).href+'#fight');
  await page.waitForSelector('body[data-ready]');
  const files=['AssaultRifle','Shotgun','Knives','LightningGun','ChainWhip','FlameArm','TrickCleaver'];
  const icons=files.map(key=>png(path.join(project,'Content/Pressure/UI/LoadoutIcons',key+'.png')));
  await page.evaluate(async ([valve,icons])=>{
    await load('valve',valve);
    await Promise.all(icons.map((url,i)=>load('icon'+i,url)));
    window.sheet=(w,h,draw)=>{
      const img=buffer(w,h);using(img,draw);
      return img.toDataURL().split(',')[1]
    }
  },[png(path.join(mock,'valve.png')),icons]);
  async function save(name,draw){
    const data=await page.evaluate(draw);
    fs.writeFileSync(path.join(__dirname,'T_Gauge'+name+'.png'),Buffer.from(data,'base64'));
    console.log(name,Math.floor(data.length*.75))
  }
  // 7 poses plus glints in the lower half. Same arrangement for the two longer tips.
  await save('Glass',()=>sheet(1920,1920,()=>{
    for(let i=0;i<7;i++){
      at(i%4*480+136,Math.floor(i/4)*480+332,()=>{
        c.beginPath();c.rect(-135,-331,478,478);c.clip();
        buildValvePlate(null,stepArt(i+1))
      });
      c.drawImage(glintMask(i+1),0,329,470,478,i%4*480+8,961+Math.floor(i/4)*480,470,478)
    }
  }));
  await save('Reach',()=>sheet(1600,1680,()=>{
    for(let i=0;i<2;i++){
      at(i*800+128,660,()=>extensions(stepArt(8+i)));
      c.drawImage(glintMask(8+i),i*800,840)
    }
  }));
  await save('Break',()=>sheet(3072,1152,()=>at(512,960,()=>{
    breakScreen(null,1);extensions(1,true)
  })));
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
