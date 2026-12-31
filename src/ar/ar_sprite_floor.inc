/* Placement for the display pass only. Keep the original tracking pose,
 * card art, timing, world positions and animation state intact. */
static bool floor_sprite(const ar_game *g, const ag_monster *m, const ar_se3 *pose,
                         const float X[3], const vx_frame *v, const ad_flat *fl,
                         ad_flat *front, ad_flat *back) {
    if (!fl->ok || !m->alive || v->cell || !v->rim || flies(m->actor) ||
        m->spot != 1 || !(m->tall > 0)) return false;
    const int id=m->actor;
    const float sole=(dm_box[id].low+1)/48.f;
    const float span=sole-dm_box[id].top/48.f;
    if (span < .1f) return false;
    float F[3],T[3],fx,fy,hx,hy;
    for(int k=0;k<3;k++) {
        F[k]=X[k]+g->up[k]*((1-sole)*m->tall);
        T[k]=F[k]+g->up[k]*(m->tall*span);
    }
    if (!ar_project(&g->lens,pose,F,&fx,&fy) || !ar_project(&g->lens,pose,T,&hx,&hy)) return false;
    const float dx=hx-fx,dy=hy-fy,len=hypotf(dx,dy);
    if (!(len>3 && len<1800 && fabsf(fx)<2400 && fabsf(fy)<2400)) return false;
    // Extreme views approaching the plane keep the original close-up handling.
    const float scale=len/span;
    if (!(scale>5 && scale<1100 && scale<1.65f*fl->size && scale>.48f*fl->size)) return false;
    const float ux=dx/len,uy=dy/len;
    // Offsets in consecutive walk frames can move the bottom row a pixel or two.
    // Compensate small animation padding without moving the world anchor.
    const float bottom=v->by+v->k*(float)v->h;
    const float foot=fabsf(bottom-sole)<.09f ? bottom:sole;
    const float cx=fx+g->ox+ux*(foot-.5f)*scale;
    const float cy=fy+g->oy+uy*(foot-.5f)*scale;
    *front=ad_place_card(cx,cy,scale,ux,uy,false);
    if (!front->ok) return false;
    // Depth comes from a very shallow dark rim. Its displacement is limited
    // to three display pixels so oblique views never produce a second body.
    const float lip=fminf(1.5f,scale*.016f);
    *back=ad_place_card(cx-uy*lip,cy+ux*lip,scale,ux,uy,false);
    return true;
}
