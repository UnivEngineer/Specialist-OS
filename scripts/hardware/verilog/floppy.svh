// ВГ93 заменён источником сигналов. Выходы ОК без внешних подтяжек должны отпускать шину.
pullup(R3[1]), (R12[1]);
function automatic oc(input active);
    oc = active ? 1'b0 : 1'bz;
endfunction
reg reset_n=1, wr_n=1, u3_n=1, hld=0, drq=0, intrq=0;
reg [1:0] addr=0;
reg [3:0] d=0;
reg step=0, dir=0, wg=0, early=0, late=0, tg43=0;
assign {XP1[56],XP1[54],XP1[50],XP1[20],XP1[19]} = {reset_n,wr_n,u3_n,addr};
assign {XP1[27],XP1[25],XP1[23],XP1[21]} = d;
assign {DD1[28],DD1[38],DD1[39]} = {hld,drq,intrq};
assign {DD1[15],DD1[16],DD1[30],DD1[17],DD1[18],DD1[29]} = {step,dir,wg,early,late,tg43};
wire [3:0] select_n = {DD12[9],DD3[11],DD11[11],DD11[3]};
task automatic store(input [1:0] a, input [3:0] data);
    addr=a; d=data; #20;
    wr_n=0; #20;
    `CHECK(select_n == 4'hf)
    u3_n=0; #20;
    `CHECK(select_n == ~(4'b1 << a))
    wr_n=1; #20; u3_n=1; #20;
    `CHECK(select_n == 4'hf)
endtask

integer i;
reg sel, motor;
initial begin
    #30; reset_n=0; #50; reset_n=1; #50;
    `CHECK(XP1[43] === 1'bz)
    for (i=0; i<64; i=i+1) begin
        {step,dir,wg,early,late,tg43} = i[5:0];
        hld = i[5];
        store(3,i[3:0]);  // FFF3h, биты 1 и 2 инверсные.
        store(2,i[4]);
        store(1,i[0]);
        sel = hld | !i[1];
        motor = hld | (i[4] & !i[2]);
        `CHECK({XP2[12],XP2[14]} === {oc(sel & i[0]),oc(sel & !i[0])})
        `CHECK({XP2[16],XP2[10]} === {oc(motor & i[0]),oc(motor & !i[0])})
        `CHECK({XP2[20],XP2[18],XP2[24],XP2[32]} === {oc(step),oc(dir),oc(wg),oc(i[4])})
        `CHECK({DD1[37],DD3[4]} == {i[0],~i[3]})
        `CHECK({DD9[2],DD9[3],DD9[4]} == {late & tg43,~((early | late) & tg43),early & tg43})
    end
    store(0,0);
    `CHECK(XP1[43] == 0)
    drq=1; #40;
    `CHECK(XP1[43] === 1'bz)
    drq=0; #40; store(0,0);
    `CHECK(XP1[43] == 0)
    intrq=1; #40;
    `CHECK(XP1[43] === 1'bz)
    done();
end
