"""Bake the gauge's crack and death-title sheets from the HUD prototype.

Python twin of export.cjs for the sheets that change with the crack and death art
(Glass, Reach, Title, Panes). Needs Python Playwright and Microsoft Edge; no game or network.

    python Pressure/ArtSource/UI/gauge/bake_gauge.py [Glass] [Reach] [Title] [Panes]

Then import with Scripts/import_gauge_art.py. The prototype lives in
design/ux/hud-mockups/round6/rupture.html (loads round5/gauge.js).
"""
import base64
import pathlib
import sys

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[3]
PAGE = REPO / "design/ux/hud-mockups/round6/rupture.html"

# Each entry returns base64 PNG data from inside the page. Sheet sizes and the dial
# origin (160,760) are what the HUD's UVs and M_GaugeGlass expect.
SHEETS = {
    # Every crack the dial can show, fully grown: the plate at step 7 plus the extensions at 10.
    "Glass": """() => sheet(896,928,()=>{
        panes=false;
        at(160,760,()=>{buildValvePlate(7);extensions(10)});
        window.full=c.getImageData(0,0,896,928).data
    })""",
    # Panes stay off from the Glass pass: the tint must not count as crack coverage.
    # Each pixel's first half-coverage along the growth, in hundredths of a pressure
    # point. R is the high byte, G the low byte. Requires the Glass pass first.
    "Reach": """() => sheet(896,928,()=>{
        const out=c.createImageData(896,928),mask=out.data;
        const work=buffer(896,928);
        work.getContext('2d',{willReadFrequently:true});
        using(work,()=>{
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
        // Pad one texel around ink so nearest sampling of arrival stays independent of the
        // bilinear sampling of the antialiased stroke.
        const copy=mask.slice();
        for(let p=0;p<mask.length;p+=4){
          if(copy[p+3])continue;
          for(let d of [-4,4,-3584,3584,-3588,3588,-3580,3580]){
            if(copy[p+d+3]){mask[p]=copy[p+d];mask[p+1]=copy[p+d+1];break}
          }
          mask[p+3]=255
        }
        c.putImageData(out,0,0)
    })""",
    # The death title's final frame: deathArt() fills 1664 x 672 at 1080p around its
    # centre. Drawn at 2x so it holds up at 4K; the HUD draws it at S(1664) x S(672).
    "Title": """() => { deathRes=2; panes=true;
        try { return sheet(3328,1344,()=>at(1664,672,deathArt,0,2)) } finally { deathRes=1 } }""",
    # Tinted facets near the rim, one 320 x 320 tile per crack step 1-7.
    "Panes": """() => { panes=true; return sheet(960,960,()=>{
        for(let i=0;i<7;i++)c.drawImage(valveTint(i+1),i%3*320,Math.floor(i/3)*320)
    }) }""",
}


def main(names):
    names = names or list(SHEETS)
    if "Reach" in names and "Glass" not in names:
        names = ["Glass"] + names  # Reach reads the Glass pass
    with sync_playwright() as p:
        browser = p.chromium.launch(channel="msedge", headless=True,
                                    args=["--disable-gpu", "--allow-file-access-from-files"])
        try:
            page = browser.new_page()
            page.goto(PAGE.as_uri() + "#fight")
            page.wait_for_selector("body[data-ready]")
            page.evaluate("""() => { window.sheet=(w,h,draw)=>{
                const img=buffer(w,h);using(img,draw);
                return img.toDataURL().split(',')[1] } }""")
            for name in [n for n in SHEETS if n in names]:
                data = page.evaluate(SHEETS[name])
                out = HERE / ("T_Gauge" + name + ".png")
                out.write_bytes(base64.b64decode(data))
                print(name, out.stat().st_size)
        finally:
            browser.close()


if __name__ == "__main__":
    main(sys.argv[1:])
