catch {exec ls}
catch {open /etc/passwd}
catch {open "|ls"}
catch {socket localhost 80}
catch {load libc.so}
catch {source /etc/hosts}
catch {gets stdin}
catch {file delete -force /tmp/hefesto-never}
catch {glob /*}
catch {cd /}
catch {interp create}
catch {package require http}
catch {namespace exists ::magic}
hefesto::plugin::on_shutdown { set ::bye 1 }
