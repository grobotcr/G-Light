import cairocffi as cairo, math, sys
LIME=(0.80,0.97,0.42)
def mark(ctx, s, tile=True):
    if tile:
        r=s*0.22
        ctx.new_path(); ctx.arc(r,r,r,math.pi,1.5*math.pi); ctx.arc(s-r,r,r,1.5*math.pi,0); ctx.arc(s-r,s-r,r,0,0.5*math.pi); ctx.arc(r,s-r,r,0.5*math.pi,math.pi); ctx.close_path()
        g=cairo.LinearGradient(0,0,0,s); g.add_color_stop_rgb(0,0.12,0.13,0.16); g.add_color_stop_rgb(1,0.06,0.07,0.09)
        ctx.set_source(g); ctx.fill_preserve(); ctx.clip()
    cx,cy,R=s*0.47,s*0.53,s*0.27
    w=s*0.085
    # haz de luz que sale de la apertura de la G (arriba a la derecha)
    a0,a1=-0.88,-0.22
    ctx.new_path(); ctx.move_to(cx,cy)
    ctx.line_to(cx+math.cos(a0)*s*0.62, cy+math.sin(a0)*s*0.62)
    ctx.line_to(cx+math.cos(a1)*s*0.62, cy+math.sin(a1)*s*0.62); ctx.close_path()
    g=cairo.RadialGradient(cx,cy,R*0.5,cx,cy,s*0.6); g.add_color_stop_rgba(0,*LIME,0.6); g.add_color_stop_rgba(1,*LIME,0.0)
    ctx.set_source(g); ctx.fill()
    # G: arco grueso con la barra hacia el centro
    ctx.set_line_cap(cairo.LINE_CAP_ROUND); ctx.set_line_width(w); ctx.set_source_rgb(*LIME)
    ctx.new_path(); ctx.arc(cx,cy,R,-0.05+0.0, -1.05+2*math.pi); ctx.stroke()
    ctx.new_path(); ctx.move_to(cx+R, cy-0.0); ctx.line_to(cx+R*0.25, cy); ctx.stroke()
    # punto de la lámpara
    ctx.new_path(); ctx.arc(cx,cy,w*0.55,0,2*math.pi); ctx.set_source_rgb(1,1,0.92); ctx.fill()

def png(path,s,tile=True):
    surf=cairo.ImageSurface(cairo.FORMAT_ARGB32,s,s); ctx=cairo.Context(surf); mark(ctx,s,tile); surf.write_to_png(path)
png(sys.argv[1]+'/G-Light.png',1024)
png(sys.argv[1]+'/logo-mark.png',256)
