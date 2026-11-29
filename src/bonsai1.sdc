create_clock -name sys_clk -period 37.037 [get_ports {sys_clk}]
create_generated_clock -name serial_clk -source [get_ports {sys_clk}] -divide_by 15 [get_nets {serial_clk}]
create_generated_clock -name lpt_clk -source [get_ports {sys_clk}] -divide_by 1406 [get_nets {lpt_clk}]
set_clock_groups -asynchronous -group {sys_clk} -group {lpt_clk}